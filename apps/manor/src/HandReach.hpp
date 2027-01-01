// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <game/world/Use.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <string_view>

namespace manor {

// Her left hand goes to what she uses (ADR-0239): out, on it for a moment, and back to where it was. As numbers, so
// that it is tested without a scene.

/// Seconds until it is there, until it has closed on the thing, which is then used, how long it stays, and how long it
/// takes back.
inline constexpr float kHandArrives = 0.30f;
inline constexpr float kHandReaches = 0.42f;
inline constexpr float kHandStays = 0.14f;
inline constexpr float kHandReturns = 0.38f;

/// What the fingers do on a thing: they pinch a knob, close on what is taken, or one of them presses; and in a drawer
/// or a cupboard, they let the knob go, spread, and close. On a door that her body opens, the palm lies flat; and on a
/// door's round knob, the whole hand closes (ADR-0241), as do the thumb and the first finger on furniture's (ADR-0242).
enum class Touch : std::uint8_t { Pinch, Take, Press, Rummage, Push, Knob };
[[nodiscard]] Touch TouchOf(const game::Use& use);

/// How far her shoulder goes along with an arm that reaches far.
inline constexpr float kShoulderReaches = 0.34f;

/// What her arm goes past on its way into furniture: the front of a drawer, over it, or a door that swung open, round
/// its edge.
struct WayIn {
    enum class Past : std::uint8_t { Nothing, Front, Leaf };
    Past past = Past::Nothing;
    /// The handle as it is now, the way out of the front it is on, and how high a drawer's front is.
    glm::vec3 at{0.0f};
    glm::vec3 out{0.0f, 0.0f, 1.0f};
    float top = 0.0f;
    /// Where a door is hung, and how far from there its free edge is.
    glm::vec3 hinge{0.0f};
    float width = 0.0f;
    /// How far her hand drops on its way round it, to go by below her eyes.
    float drops = 0.0f;
    /// How far aside of the straight way the hand goes, in and back out.
    glm::vec3 round{0.0f, 0.14f, 0.0f};
};

struct HandReach {
    glm::vec3 place{0.0f};
    /// Where it was as it left for there, when it was already out, and the seconds since.
    glm::vec3 from{0.0f};
    float moving = kHandArrives;
    /// How much the hand showed her its thumb's side when it went for this.
    float shownFrom = 0.0f;
    Touch touch = Touch::Take;
    /// It is a door's knob: she keeps her head back from the leaf.
    bool door = false;
    /// Out of what a palm pushes, towards her.
    glm::vec3 flat{0.0f, 0.0f, 1.0f};
    WayIn way;
    /// How the knob it is on lies, how far it has turned it, from 0 to 1, and for how long it has gone with the door.
    game::KnobLies knob;
    /// The way out of furniture's front when she took its handle, if it has one.
    glm::vec3 shut{0.0f};
    float turned = 0.0f;
    float swings = 0.0f;
    /// How far the hand has let the knob go and left it, from 0 to 1.
    float leaves = 0.0f;
    /// Seconds since it left, or below 0 while it does nothing.
    float time = -1.0f;

    [[nodiscard]] bool Active() const { return time >= 0.0f; }
};

/// The clip that has the fingers do what they do now (make_reach_clips.py).
[[nodiscard]] std::string_view FingersOf(const HandReach& reach);
/// Where in the space of the hand's bone a thing is held by them.
[[nodiscard]] glm::vec3 HeldAt(Touch touch, const game::KnobLies& knob = {});

/// How much the hand turns its thumb's side to her eyes, from 0 to 1: she sees what she pinches, and one that goes
/// into a drawer or presses points ahead.
[[nodiscard]] float ShownOf(const HandReach& reach);

/// How much of the way the hand is there, from 0 to 1, at a time since it left: quick to go, slower to come back.
[[nodiscard]] float ReachWeight(float time);
/// Sends the hand to a thing: out, or on from where it is.
void ReachOn(HandReach& reach, const glm::vec3& place, Touch touch);
/// Seconds until it is over where it goes: longer round a door.
[[nodiscard]] float ArrivesIn(const HandReach& reach);
/// The place it is over now.
[[nodiscard]] glm::vec3 PlaceOf(const HandReach& reach);
/// Moves its time on; held, it stays on the thing; past its way back, it does nothing again.
void StepReach(HandReach& reach, float seconds, bool held = false);

/// Where the wrist goes, the side the elbow bends to and how the hand is turned, in the world. The fingers are on the
/// thing, or, when it is further than the arm goes, before it on the line from the eyes, where they are seen on it.
/// hand is how far from the wrist they hold it, shown what ShownOf says, and flat, unless
/// it is zero, the way out of what a palm pushes, its fingers up. For her right hand, all of it is the other way round.
struct ArmReach {
    glm::vec3 wrist{0.0f};
    glm::vec3 elbow{0.0f};
    /// The way from the wrist to what is held, and the way across the palm to the first of them.
    glm::vec3 fingers{0.0f, 0.0f, -1.0f};
    glm::vec3 across{1.0f, 0.0f, 0.0f};
    /// Where the shoulder is for the arm to bend so, if it is not where the clip has it.
    std::optional<glm::vec3> shoulder;
};
[[nodiscard]] ArmReach ReachFor(const glm::vec3& place, const glm::vec3& eyes, const glm::quat& look,
                                const glm::vec3& shoulder, float hand, float shown,
                                const glm::vec3& flat = glm::vec3(0.0f), bool right = false);

/// Seconds it takes to close on a shut door's knob once there, to turn it, and to let it come back.
inline constexpr float kKnobCloses = 0.24f;
inline constexpr float kKnobTurns = 0.24f;
inline constexpr float kKnobReturns = 0.45f;
/// And to let it go: the fingers open, and then the hand leaves.
inline constexpr float kKnobLeaves = 0.28f;
/// Furniture's sooner, and only just off it: the hand goes on into the drawer.
inline constexpr float kHandleLeaves = 0.18f;
/// Turns the knob on, or lets it come back.
void TurnKnob(HandReach& reach, float seconds, bool on);
/// Opens the fingers off a knob and takes the hand from it.
void LeaveKnob(HandReach& reach, float seconds);
/// The same for her left hand on a door's round knob: how it lies follows the door, not her look, and a little her own
/// place once the door has gone round. Her hand comes from the knob's left; where the door's frame is there, from the
/// front.
[[nodiscard]] ArmReach ReachKnob(const HandReach& reach, const glm::vec3& eyes, const glm::quat& look);

/// From the eyes to the left shoulder, in the space of the look.
inline constexpr glm::vec3 kShoulder{-0.17f, -0.23f, -0.02f};
/// Her left hand in a drawer or a cupboard: flat over what is there, its palm down, and feeling about.
/// Her wrist comes over a drawer's front, and her elbow stays on the open side of a door.
[[nodiscard]] ArmReach ReachIn(const HandReach& reach, const glm::vec3& eyes, const glm::quat& look);
/// An arm on its way from where it was to where it is to be, from 0 to 1. Its hand is as it is to be.
[[nodiscard]] ArmReach Between(const ArmReach& was, const ArmReach& is, float way);

/// The same for how a hand is turned. side is the way across the palm to the first finger, in the hand's space: a hand
/// that turns over does so with its thumb up, as no wrist goes the other way round.
[[nodiscard]] glm::quat TurnedBetween(const glm::quat& was, const glm::quat& is, const glm::vec3& side, float way);

/// Meters the body leans towards a thing this far from the eyes: less for a door, and nearer again for its round knob,
/// so that her arm is not stretched out to it.
[[nodiscard]] float LeanFor(float distance, bool door = false, bool knob = false);

} // namespace manor
