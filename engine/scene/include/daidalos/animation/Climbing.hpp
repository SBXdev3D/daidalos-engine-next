// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/math/Transform.hpp>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

// Climbing a ladder (ADR-0220): where a body, its hands and its feet are at each moment of a climb, from the ladder and
// the body's own lengths alone, with no clip. The hands and feet are on rungs, whatever their spacing and lean.
namespace daidalos::animation {

struct ClipSet;

/// A ladder in the world. Meters along it are from its foot, up its rails.
struct LadderLine {
    /// The middle of the line its rungs are on, at its foot.
    glm::vec3 foot{0.0f};
    /// Up its rails, and out of it towards who climbs, both of unit length and square to each other.
    glm::vec3 along{0.0f, 1.0f, 0.0f};
    glm::vec3 toward{0.0f, 0.0f, 1.0f};
    /// Meters between its rails.
    float width = 0.4f;
    /// Where its first rung is, and how far each is from the one below.
    float first = 0.3f;
    float spacing = 0.3f;
    std::uint32_t rungs = 10;
    /// How long its rails are.
    float rails = 3.3f;
    /// The floor at its top, how high in the world, and how far behind the ladder one stands on it; none for a ladder
    /// that ends against a wall.
    std::optional<float> floor;
    float landing = 0.5f;
    /// Its steps are flat treads, too deep to close a hand on: the hands hold the rails beside them.
    bool treads = false;

    /// The middle of a rung.
    [[nodiscard]] glm::vec3 Rung(float number) const { return foot + (along * (first + (spacing * number))); }
    /// How far up the ladder its top's floor is.
    [[nodiscard]] float FloorAlong() const;
};

enum class Limb : std::uint8_t { LeftHand, RightHand, LeftFoot, RightFoot };
inline constexpr std::size_t kLimbs = 4;

/// What a hand or a foot holds or stands on.
enum class Hold : std::uint8_t { None, Rung, Rail, Floor };

/// Where a palm or a sole is, in the world.
struct Grip {
    glm::vec3 at{0.0f};
    /// The way the fingers or the toes point (-Z) and the back of the hand or the top of the foot (+Y).
    glm::quat turn{1.0f, 0.0f, 0.0f, 0.0f};
    Hold hold = Hold::None;
    /// The rung's number, for one on a rung.
    std::uint32_t rung = 0;
    /// How much the climb has the limb, or leaves it to what plays.
    float weight = 0.0f;
    /// How closed the hand is, from 0 to 1.
    float closed = 0.0f;
};

/// A body on a ladder at one moment, in the world.
struct ClimbPose {
    glm::vec3 pelvis{0.0f};
    /// The way the hips face (-Z) and their up (+Y).
    glm::quat turn{1.0f, 0.0f, 0.0f, 0.0f};
    /// Radians the back bends forward, and the head looks up.
    float lean = 0.0f;
    float look = 0.0f;
    std::array<Grip, kLimbs> limbs;
    /// How much of the body the climb has: it takes it from what plays as it starts, and gives it back.
    float weight = 0.0f;
};

/// The nodes of a body that climbs, by name. The left side is first.
struct ClimberNames {
    std::string pelvis = "pelvis";
    std::vector<std::string> spine{"spine_01", "spine_02", "spine_03"};
    std::string neck = "neck_01";
    std::string head = "head";
    struct Arm {
        std::string upper;
        std::string lower;
        std::string hand;
        /// The first joint of the fingers by the thumb and furthest from it, and of the one between.
        std::string index;
        std::string middle;
        std::string pinky;
    };
    struct Leg {
        std::string thigh;
        std::string calf;
        std::string foot;
        std::string ball;
    };
    std::array<Arm, 2> arms{{{"upperarm_l", "lowerarm_l", "hand_l", "index_01_l", "middle_01_l", "pinky_01_l"},
                             {"upperarm_r", "lowerarm_r", "hand_r", "index_01_r", "middle_01_r", "pinky_01_r"}}};
    std::array<Leg, 2> legs{{{"thigh_l", "calf_l", "foot_l", "ball_l"}, {"thigh_r", "calf_r", "foot_r", "ball_r"}}};
};

/// The body that climbs: its nodes and its lengths, measured from the pose its model rests in.
class ClimberRig {
public:
    /// Nothing when a node is missing. scale is how large the model is placed.
    [[nodiscard]] static std::optional<ClimberRig> Make(const ClipSet& clips, const ClimberNames& names = {},
                                                        float scale = 1.0f);

    /// Meters, in the world: the hips' height as it stands, the shoulders' over the hips, a leg's reach from hip to
    /// ankle and the ankle's place over the sole's front, an arm's reach from shoulder to wrist, half the hips' width.
    struct Lengths {
        float hips = 0.92f;
        float shoulders = 0.48f;
        float leg = 0.84f;
        float ankleUp = 0.1f;
        float ankleBack = 0.12f;
        float arm = 0.49f;
        float halfHips = 0.1f;
        float halfShoulders = 0.17f;
    };
    [[nodiscard]] const Lengths& Measures() const { return m_lengths; }

    /// Puts a pose on the ladder, marking the nodes it moves. worldToModel takes the climb's places into the model's
    /// space.
    void Apply(std::span<math::Transform> pose, std::span<const std::int32_t> parents, const ClimbPose& climb,
               const glm::mat4& worldToModel, std::vector<std::uint8_t>& moved) const;

    /// Where a palm and a sole of a pose are, in the model's space: what a climb puts on its grips.
    [[nodiscard]] glm::vec3 Contact(std::span<const glm::mat4> model, Limb limb) const;

private:
    struct Finger {
        std::uint32_t node = 0;
        glm::quat rest{1.0f, 0.0f, 0.0f, 0.0f};
        /// The axis it closes about, in its own space.
        glm::vec3 axis{1.0f, 0.0f, 0.0f};
        float most = 1.0f;
    };
    /// A limb's two bones and its end, the end's turn in the resting model's space, and what the climb holds with, in
    /// the end's own space.
    struct Chain {
        std::uint32_t root = 0;
        std::uint32_t middle = 0;
        std::uint32_t end = 0;
        /// From a grip's frame to the end's rotation in the model's space.
        glm::quat fromGrip{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 contact{0.0f};
        std::vector<Finger> fingers;
    };

    std::uint32_t m_pelvis = 0;
    /// From the climb's frame (-Z ahead, +Y up) to the pelvis's rotation in the model's space.
    glm::quat m_fromBody{1.0f, 0.0f, 0.0f, 0.0f};
    std::vector<std::uint32_t> m_spine;
    std::uint32_t m_neck = 0;
    std::uint32_t m_head = 0;
    std::array<Chain, kLimbs> m_chains;
    Lengths m_lengths;
};

/// A hand or a foot that met what it reached for.
struct ClimbContact {
    Limb limb = Limb::LeftHand;
    Hold hold = Hold::Rung;
    std::uint32_t rung = 0;
    glm::vec3 at{0.0f};
};

/// Where a body stands: its feet, and the way it faces, level.
struct Standing {
    glm::vec3 feet{0.0f};
    glm::vec3 facing{0.0f, 0.0f, -1.0f};
};

/// One body's climb, from stepping onto a ladder to stepping off it.
class Climb {
public:
    enum class End : std::uint8_t { Bottom, Top };
    enum class Phase : std::uint8_t {
        GettingOn,
        Climbing,
        GettingOff,
        /// Down the rails, its feet off the rungs (Slide), to stand at the foot.
        Sliding,
        /// It stands off the ladder: the climb is over.
        Done,
    };

    Climb(const LadderLine& ladder, const ClimberRig::Lengths& body, End from, const Standing& standing);

    /// Moves it on. wanted is how fast it climbs, in meters a second along the ladder, up or, below 0, down; at 0 it
    /// finishes the step it is on and rests, both hands and both feet on rungs. blocked: something is over it, so it
    /// goes no higher.
    void Advance(float delta, float wanted, bool blocked = false);

    /// Lets the rungs go and slides down the rails, if it is on the ladder and high enough for it. False, and nothing
    /// changed, if not.
    bool Slide();
    [[nodiscard]] bool MaySlide() const { return m_phase == Phase::Climbing && m_rung >= kSlidesFrom; }
    /// Meters a second it slides at now.
    [[nodiscard]] float SlideSpeed() const { return m_phase == Phase::Sliding ? m_slideSpeed : 0.0f; }

    [[nodiscard]] Phase Where() const { return m_phase; }
    /// Whether it rests on the ladder, all four on their holds.
    [[nodiscard]] bool Resting() const { return m_phase == Phase::Climbing && !m_step.has_value(); }
    /// The foot that stays on its rung: of a step, the one that does not go; at rest, the lower one.
    [[nodiscard]] Limb StandingFoot() const;
    /// The rung its lower foot is on, or was last.
    [[nodiscard]] std::uint32_t Rung() const { return m_rung; }
    /// The highest its lower foot goes.
    [[nodiscard]] std::uint32_t HighestRung() const { return m_highest; }
    /// The end it got off at, once done.
    [[nodiscard]] End At() const { return m_at; }
    [[nodiscard]] const LadderLine& Ladder() const { return m_ladder; }
    [[nodiscard]] const ClimberRig::Lengths& Body() const { return m_body; }

    /// The body now.
    [[nodiscard]] const ClimbPose& Pose() const { return m_pose; }
    /// Where the body's own place is now: as far under its hips as when it stands.
    [[nodiscard]] Standing Place() const;
    /// The contacts since the last call, in order.
    [[nodiscard]] std::vector<ClimbContact> TakeContacts();

    /// Where it stands before it gets on, and once it is off.
    [[nodiscard]] Standing StandingAt(End end) const;
    /// All four on rungs, with the lower foot on this one.
    [[nodiscard]] ClimbPose RestAt(std::uint32_t rung) const;

private:
    struct Key {
        float at = 0.0f;
        glm::vec3 pelvis{0.0f};
        glm::quat turn{1.0f, 0.0f, 0.0f, 0.0f};
        float lean = 0.0f;
    };
    struct Move {
        Limb limb = Limb::LeftHand;
        float leaves = 0.0f;
        float arrives = 1.0f;
        Grip to;
        /// How far off the straight line it goes, halfway.
        glm::vec3 arc{0.0f};
    };
    /// A stretch of the climb, which can be gone through either way: a step up, getting on, climbing over the top.
    struct Passage {
        float seconds = 1.0f;
        std::array<Grip, kLimbs> from;
        std::vector<Key> keys;
        std::vector<Move> moves;
        /// Part of its rise is even, as a step's is within a climb.
        bool step = false;
    };

    /// The lowest rung it slides from.
    static constexpr std::uint32_t kSlidesFrom = 2;

    [[nodiscard]] Grip OnRung(Limb limb, std::uint32_t rung) const;
    /// A hand round a rail, or a foot against its side, so far up the ladder.
    [[nodiscard]] Grip OnRail(Limb limb, float along) const;
    /// How a hand lies on a rail: the left's side is -1.
    [[nodiscard]] glm::quat OverRail(float side) const;
    /// Moves a slide on.
    void SlideOn(float delta);
    [[nodiscard]] ClimbPose Stand(const Standing& standing) const;
    [[nodiscard]] Passage StepFrom(std::uint32_t rung) const;
    [[nodiscard]] Passage Walk(const Standing& from, const Standing& to) const;
    [[nodiscard]] Passage FromFloor() const;
    [[nodiscard]] Passage OverTop() const;
    [[nodiscard]] ClimbPose Evaluate(const Passage& passage, float time) const;
    void Touch(const Passage& passage, float from, float to);
    /// Goes through a passage for so many seconds; returns those left over once it is through.
    [[nodiscard]] float Through(const Passage& passage, float delta, float way);
    void Start(Passage passage, bool backwards);

    LadderLine m_ladder;
    ClimberRig::Lengths m_body;
    /// How far out from the rungs the hips are, and over the lower foot's rung.
    float m_out = 0.3f;
    float m_over = 0.85f;
    /// The lower hand's rung over the lower foot's.
    std::uint32_t m_reach = 4;
    std::uint32_t m_highest = 0;
    glm::quat m_onLadder{1.0f, 0.0f, 0.0f, 0.0f};
    /// Level, facing the ladder.
    glm::vec3 m_ahead{0.0f, 0.0f, -1.0f};

    Phase m_phase = Phase::GettingOn;
    End m_at = End::Bottom;
    std::uint32_t m_rung = 0;
    /// The passages left to get on, and the one under way: on the ladder, a step.
    std::vector<std::pair<Passage, bool>> m_next;
    std::optional<Passage> m_step;
    float m_time = 0.0f;
    float m_way = 1.0f;
    float m_speed = 0.0f;
    float m_look = 0.0f;
    /// A slide: the body as it has the rails, how far down it has to go and has gone, and how fast.
    ClimbPose m_onRails;
    float m_slideWay = 0.0f;
    float m_slid = 0.0f;
    float m_slideSpeed = 0.0f;
    ClimbPose m_pose;
    std::vector<ClimbContact> m_contacts;
};

} // namespace daidalos::animation
