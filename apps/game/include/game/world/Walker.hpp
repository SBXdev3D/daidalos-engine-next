// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Climbing.hpp>
#include <daidalos/ecs/Entity.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/scene/Scene.hpp>

#include <glm/vec3.hpp>

#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Carrier.hpp"
#include "Interactables.hpp"
#include "Use.hpp"

namespace game {

/// Whether someone who explores a level has something left to do with a thing (ADR-0209), from where their eyes would
/// be: what lies there is taken, the furniture searched, a file read, a dial turned until it shows its solution once
/// they have what it needs, a door opened once they can. Not the switches, the item boxes and the typewriters.
[[nodiscard]] bool ToBeUsed(daidalos::ecs::World& world, const Carrier& carrier, const Usable& thing,
                            const glm::vec3& eye);

/// Why a thing is still to be used, for a report: "locked, and nothing gave raven", "it needs file:gauge_sheet".
/// Empty when nothing of its own keeps it from being used: no way leads to it, then.
[[nodiscard]] std::string WhatKeeps(daidalos::ecs::World& world, const Carrier& carrier, const Usable& thing);

/// Where to walk to from there, on the way to next: round the end of a leaf that stands open across it, from its hinge
/// by its handle, so long; else next.
[[nodiscard]] glm::vec3 RoundLeaf(const glm::vec3& feet, const glm::vec3& next, const glm::vec3& hinge,
                                  const glm::vec3& handle, float length);

/// Whether a walk goes on: how long since it last came nearer to its end.
class StillWatch {
public:
    /// After a moment, with so many metres of the way left: the seconds since it was a hand nearer than ever.
    float Update(float left, float delta);
    void Reset() { *this = {}; }

private:
    float m_least = std::numeric_limits<float>::max();
    float m_seconds = 0.0f;
};

/// The doors that stood open once: the house may shut one behind whoever came through it (ADR-0194), which then has
/// nothing left to show.
class OpenedDoors {
public:
    void Look(daidalos::ecs::World& world);
    [[nodiscard]] bool Contains(daidalos::ecs::Entity door) const;

private:
    std::set<std::uint64_t> m_doors;
};

/// Walks a level whole (ADR-0209), as someone who explores it would: along the navigation mesh to what can be used,
/// using it as the action button does, what it carries opening what takes it, until no way leads to anything new. What
/// is then left is the level's problem: a room it did not come to, a key it did not find, a puzzle it could not solve.
/// It only says how to move; a game makes input of it.
class Walker {
public:
    /// How to move for a frame: the way to look, whether to go that way, run, step aside (-1 left, 1 right), and press
    /// the action button. On a ladder, forward and back climb.
    struct Moves {
        std::optional<glm::vec3> look;
        bool forward = false;
        bool back = false;
        bool run = false;
        int aside = 0;
        bool use = false;
    };

    /// A frame of play, not of a pause or a cinematic.
    [[nodiscard]] Moves Step(daidalos::scene::Scene& scene, daidalos::ecs::Entity entity, Carrier& carrier,
                             float delta);
    /// It ends here, wherever it is: what is left is the problems.
    void Conclude(daidalos::scene::Scene& scene, const Carrier& carrier);

    [[nodiscard]] bool Done() const { return m_done; }
    /// What it could not do, once done. None for a level that can be walked whole.
    [[nodiscard]] const std::vector<std::string>& Problems() const { return m_problems; }
    /// Things used, metres walked and seconds played.
    [[nodiscard]] int Used() const { return m_used; }
    [[nodiscard]] double Metres() const { return m_metres; }
    [[nodiscard]] double Seconds() const { return m_seconds; }

private:
    struct Perch {
        daidalos::ecs::Entity ladder;
        std::uint32_t rung = 0;
        /// What it looks at from the foot to get on, and seconds since it stands there.
        glm::vec3 seen{0.0f};
        float standing = 0.0f;
    };
    struct Goal {
        /// The thing to use, or a room to go into: its id, or the scene that plays there.
        std::optional<Usable> thing;
        std::string room;
        /// Where to stand for it.
        glm::vec3 stand{0.0f};
        /// The ladder it is reached from, and the rung: it stands at the ladder's foot first.
        std::optional<Perch> perch;
        float seconds = 0.0f;
        /// Seconds since it stands there, looking at it, and since it pressed.
        float standing = 0.0f;
        std::optional<float> pressed;
    };

    [[nodiscard]] std::optional<Goal> Choose(daidalos::scene::Scene& scene, const Carrier& carrier) const;
    /// Where to stand to use a thing, among all there are, of the places a way leads to, and how long the way is.
    [[nodiscard]] std::optional<std::pair<glm::vec3, float>> StandFor(daidalos::scene::Scene& scene,
                                                                      const Carrier& carrier,
                                                                      std::span<const Usable> all,
                                                                      const Usable& thing) const;
    /// Something to take that is out of reach from the floor, and in reach from a ladder (ADR-0240).
    [[nodiscard]] std::optional<Goal> FromLadder(daidalos::scene::Scene& scene, const Carrier& carrier,
                                                 std::span<const Usable> all, std::span<const Usable> things) const;
    /// How it moves on a ladder: to the goal's rung, or down and off it.
    [[nodiscard]] Moves OnItsLadder(const daidalos::animation::Climb& climb) const;
    /// How it gets on the goal's ladder, standing at its foot.
    [[nodiscard]] Moves GetsOn(const Carrier& carrier, const glm::vec3& eye, float delta);
    /// The leaf beside it that holds it, to open or to close.
    [[nodiscard]] std::optional<Goal> LeafInTheWay(daidalos::scene::Scene& scene, const Carrier& carrier) const;
    /// The goal failed from here: it is tried from elsewhere, a few times.
    void GiveUp(std::string_view why, const Carrier& carrier);

    std::optional<Goal> m_goal;
    std::vector<glm::vec3> m_way;
    float m_wayAge = 0.0f;
    StillWatch m_still;
    /// Seconds to the next look for somewhere to go.
    float m_nextLook = 0.0f;
    /// Which side it steps to, to get round what holds it, and for how long.
    int m_side = 1;
    float m_aside = 0.0f;
    /// It looked for the leaf that holds it, where it is held.
    bool m_shutting = false;
    /// Places a thing could not be used from, and those looked at.
    std::map<std::uint64_t, std::vector<glm::vec3>> m_tried;
    std::set<std::uint64_t> m_looked;
    /// The doors it closed, held by their leaf, and how many times.
    std::set<std::uint64_t> m_shut;
    std::map<std::uint64_t, int> m_shutTimes;
    OpenedDoors m_opened;
    std::set<std::string, std::less<>> m_roomsGivenUp;
    /// Seconds with nowhere to go: a door may be let go, or a sequence end.
    float m_waiting = 0.0f;
    std::optional<glm::vec3> m_last;
    std::vector<std::string> m_problems;
    int m_used = 0;
    double m_metres = 0.0;
    double m_seconds = 0.0;
    bool m_done = false;
};

} // namespace game
