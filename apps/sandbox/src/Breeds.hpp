// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/navigation/NavMesh.hpp>

#include <string_view>

namespace sandbox {

/// What kind of creature a zombie is (ADR-0149): its body, its pace and how it attacks. The house's dead walk and
/// strike; its dogs gallop, leap and bite, and hunt in packs; its master (ADR-0165) is three breeds, one after the
/// other as he is hurt.
struct Breed {
    /// Its capsule, and where its eyes are, in metres.
    float radius = 0.3f;
    float height = 1.6f;
    float eye = 1.45f;
    /// Metres a second: walking, and running while it chases (none: it walks).
    float walkSpeed = 1.3f;
    float runSpeed = 0.0f;
    /// And at most while it hunts nobody, for a body with a "hurry" clip beside its walk (ADR-0228): it goes as its
    /// walk was made, so that no two wander alike. None: as it walks.
    float strollSpeed = 0.0f;
    /// Metres a second its walk and run clips cover at their own rate.
    float walkClipSpeed = 1.155f;
    float runClipSpeed = 1.0f;
    /// Radians a second it turns.
    float turnSpeed = 3.14159265f;
    /// Metres from the player its strike reaches, the damage it does, how long a strike takes, and when in it the
    /// blow lands (a share of it).
    float reach = 1.4f;
    int damage = 12;
    float swing = 1.5f;
    float strikeAt = 0.55f;
    int health = 50;
    /// A leap at the player from this far (none: it does not leap): how fast it flies, how long the leap takes, when
    /// its bite lands, and how long before it leaps again.
    float leapRange = 0.0f;
    float leapSpeed = 0.0f;
    float leapTime = 0.0f;
    /// The shares of a leap at which it springs and at which it lands: before, it gathers itself where it stands.
    float leapSprings = 0.2f;
    float leapLands = 0.7f;
    float leapBiteAt = 0.6f;
    float leapRest = 0.0f;
    /// Whether it stalks, waits in ambush and hides when hurt, as the dead do; dogs only hunt.
    bool cunning = true;
    /// The pitch its cries are played at, and their caption.
    float voicePitch = 1.0f;
    std::string_view cry = "caption.zombie_scream";
    std::string_view groan = "caption.zombie_groan";
    /// How much of a shot's damage gets through its hide, away from its weak points (ADR-0165); how many times over
    /// a shot in a weak point counts (none: it has no weak points); and how near a weak point's middle, in metres, a
    /// shot must pass to find it.
    float hide = 1.0f;
    float weakDamage = 0.0f;
    float weakRadius = 0.0f;
    /// Whether a wound stops it for a moment, as it stops the dead.
    bool flinches = true;
    /// Whether it sees in the dark as far as in the light: the dead see who stands in the dark only up close
    /// (ADR-0070).
    bool nightSight = false;
    /// Its leap is a charge (ADR-0165): it does not turn once it has sprung, strikes whoever it runs into, and
    /// stands winded for a while where the charge ends. It does not charge from nearer than chargeFrom.
    bool charges = false;
    float chargeFrom = 0.0f;
    float winded = 0.0f;
    /// Metres from where the level put it that it goes (none: anywhere).
    float leash = 0.0f;
    /// Seconds it stands and cries, woken by a sequence (ADR-0162), before it comes.
    float rouses = 0.0f;
    /// Felled with its head on, it gets up again (ADR-0221) after so many seconds, or up to twice as many, with this
    /// share of its health (none: what falls stays down).
    float restsFor = 0.0f;
    float risesWith = 0.5f;
    /// Its leap takes hold of whoever it lands on (ADR-0222), if its body has the clips for it: it holds on, and bites
    /// for so much at a time.
    bool grabs = false;
    int bite = 0;
    /// It bangs on a door shut in its face until the door gives.
    bool bangs = false;
    /// The ways off the navigation mesh it takes (ADR-0224), if its body has the clips for them, and how fast it climbs
    /// a ladder, in metres a second.
    daidalos::navigation::NavWays ways = daidalos::navigation::kNoWays;
    float climbSpeed = 0.45f;
    /// Newtons it pushes light things aside with as it walks (ADR-0225): a chair, never a table.
    float strength = 150.0f;
    /// What it is once a leg is shot off it (none: it only limps).
    const Breed* legless = nullptr;
    /// It lies along the floor: a shot finds it by its bones, and it stands on no feet.
    bool prone = false;
    /// Its clips.
    std::string_view waits = "wait";
    std::string_view walks = "walk";
    std::string_view strikes = "attack";
    /// At this health or under, it becomes another breed (ADR-0165), and the change stops it for a while.
    int turnsAt = 0;
    const Breed* turnsInto = nullptr;
    float turning = 0.0f;
};

/// The breed a level's "creature" tag names: "dog", "boss" (as it starts), or the dead for anything else.
[[nodiscard]] const Breed& BreedOf(std::string_view creature);

/// The breed a creature is at a health (ADR-0165): what its breed has turned into, through every change.
[[nodiscard]] const Breed& BreedAt(const Breed& breed, int health);

/// How many changes lie between a creature's first breed and another of its breeds: the boss's phase, from 0. None
/// when the second is not one the first turns into.
[[nodiscard]] int ChangesBetween(const Breed& first, const Breed& now);

/// From 0 to 1: how much of its leap speed a breed has a share of the way through its leap. It springs, flies, and
/// lands.
[[nodiscard]] float LeapPush(const Breed& breed, float share);

} // namespace sandbox
