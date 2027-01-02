// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/ecs/Entity.hpp>

#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace game {

/// What the action button does to the thing it is used on (ADR-0180), which the screen says beside the button's name.
enum class UseKind : std::uint8_t {
    None,
    /// A door used by hand: opened, or, a leaf on hinges that stands open, closed.
    Open,
    Close,
    /// Something lying there, taken.
    Take,
    /// A piece of furniture, searched for what is in it (ADR-0182).
    Search,
    /// A switch on a wall, and the lights of its circuit with it (ADR-0183).
    SwitchOn,
    SwitchOff,
    /// A fuse put into its box, and a wing of the house lit with it (ADR-0216).
    PutFuse,
    /// An item box and a typewriter (ADR-0150, ADR-0152).
    ItemBox,
    Typewriter,
    /// A puzzle's dial, something to look at, and a note to read (ADR-0153, ADR-0166).
    Turn,
    Examine,
    Read,
    /// A lift, called to a landing, and one sent from inside (ADR-0219).
    CallLift,
    RideLift,
    /// A loose object, lifted, and the one held, put down (ADR-0073).
    Lift,
    Drop,
    /// Something too heavy to lift, pushed with both hands while the button is held (ADR-0239).
    Push,
    /// A ladder, got on at the end in reach (ADR-0240).
    Climb,
};

/// Something the action button can be used on: where it is, how near the eyes must be to use it, and how big it is,
/// which is how far off the middle of the view it may be.
struct Usable {
    UseKind kind = UseKind::None;
    glm::vec3 place{0.0f};
    float reach = 2.0f;
    float radius = 0.15f;
    daidalos::ecs::Entity entity;
};

/// Radians a thing's edge may be from the middle of the view to be the one used.
inline constexpr float kUseCone = 0.45f;

/// The things in reach of the eyes and before them, by their places in the list: first the one the view's middle is
/// nearest to, with a little for the nearer of two as near it. look is a unit vector.
[[nodiscard]] std::vector<std::size_t> InReach(std::span<const Usable> things, const glm::vec3& eye,
                                               const glm::vec3& look);

/// A leaf on hinges as it stands open (ADR-0170), seen from above: its hinge, the way it lies when shut (a unit
/// vector along the floor), its length, and the radians it is turned from there about the upright, with the turn's
/// sign.
struct OpenLeaf {
    glm::vec3 hinge{0.0f};
    glm::vec3 shut{1.0f, 0.0f, 0.0f};
    float length = 0.9f;
    float turned = 0.0f;
};

/// Whether someone standing at a place, radius meters wide, is where the leaf passes as it closes.
/// Meters, seen from above, from a place to a leaf as it stands.
[[nodiscard]] float FromLeaf(const OpenLeaf& leaf, const glm::vec3& place);
/// Radians a leaf is turned at a fraction of its way open, starting and stopping gently, and the fraction it is turned
/// so far at.
[[nodiscard]] float TurnedBy(float swing, float fraction);
[[nodiscard]] float FractionTurned(float swing, float turned);
/// How far open a leaf held by its knob goes, in radians from shut: turned as it was when it was taken, and since then
/// as the knob's place about the hinge has. sign is the way round it opens.
[[nodiscard]] float HeldTurn(const glm::vec3& hinge, const glm::vec3& taken, const glm::vec3& wanted, float turned,
                             float sign, float swing);
[[nodiscard]] bool InLeafsWay(const OpenLeaf& leaf, const glm::vec3& place, float radius);

/// Whether a way, places in the order they are passed, goes through a doorway hung on hinges (ADR-0192), seen from
/// above: through its line, the one from a leaf's hinge through the doorway's middle, within its width (the hinge as
/// far from the middle on the other side) and margin meters more; or is in it already, margin meters from its line.
/// A cinematic's camera opens the doors it flies through, not those it only passes.
[[nodiscard]] bool GoesThrough(std::span<const glm::vec3> way, const glm::vec3& hinge, const glm::vec3& middle,
                               float margin);

/// A thing whose origin is within this of a piece of furniture's top lies on it, not in it (ADR-0182).
inline constexpr float kOnTop = 0.03f;

/// Whether a thing at a place is in a piece of furniture that is searched, whose box in the world goes from low to
/// high: inside the box, and not on its top.
[[nodiscard]] bool InFurniture(const glm::vec3& at, const glm::vec3& low, const glm::vec3& high);

/// What a hand closes on: a door's round knob, a small or a wider knob of furniture, the left
/// edge of a door that stands ajar, a cup that is open below, or the edge of a lid.
enum class Grip : std::uint8_t { Door, Small, Wide, Edge, Cup, Lid };

/// How a door's round knob lies to the hand that takes it (ADR-0241), or a handle of furniture (ADR-0242).
struct KnobLies {
    Grip grip = Grip::Door;
    /// Out of the leaf, towards who takes it, and whether the leaf's free edge, and the frame it shuts in, are on its
    /// left as they see it.
    glm::vec3 out{0.0f, 0.0f, 1.0f};
    bool edgeLeft = false;
};

/// What the player is about to use (ADR-0180): found on each step, shown as the prompt, and done on the action
/// button. name is the text key of what it is, for the things that have one: an item's. place is where it is, which
/// the manor marks on the screen (ADR-0193).
struct Use {
    UseKind kind = UseKind::None;
    daidalos::ecs::Entity entity;
    std::string name;
    glm::vec3 place{0.0f};
    /// Its place is a handle, a knob or an edge that opens it (ADR-0239).
    bool handle = false;
    /// The door's knob, when a whole hand goes round it, and whether it is turned before the door opens (ADR-0241).
    std::optional<KnobLies> knob;
    bool turns = false;
};

/// Of the places of several handles, the one the eyes look at: the nearest to the middle of the view. Nothing of none.
[[nodiscard]] std::optional<std::size_t> LookedAt(std::span<const glm::vec3> places, const glm::vec3& eye,
                                                  const glm::vec3& look);

/// Whether a hand goes to what is used (ADR-0239): to all that is touched, not to what is only looked at, nor to what
/// both hands lift.
[[nodiscard]] bool IsTouched(UseKind kind);

} // namespace game
