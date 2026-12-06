// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sandbox {

struct Breed;

/// The most health the player has, and what a box of rounds found gives.
inline constexpr int kMaxHealth = 100;
inline constexpr int kHandgunAmmoBonus = 12;
inline constexpr int kRifleAmmoBonus = 10;

/// How the player is, as the inventory says it without a number (ADR-0193), after the first Resident Evil: fine;
/// caution from 70 down; danger from 35 down, where she limps and the wound stays at the edges of the view.
enum class Condition : std::uint8_t { Fine, Caution, Danger };
inline constexpr int kCautionHealth = 70;
inline constexpr int kDangerHealth = 35;
[[nodiscard]] constexpr Condition ConditionOf(int health) {
    return health <= kDangerHealth    ? Condition::Danger
           : health <= kCautionHealth ? Condition::Caution
                                      : Condition::Fine;
}

/// The difficulties a game with an inventory is played on (ADR-0167), as its settings, its saves and its text keys
/// (difficulty.<name>) name them. On the hard one a blow takes half as much again, a level holds less (what it
/// tags "difficulty": "normal" is not there), and a save takes an ink ribbon (ADR-0152).
inline constexpr std::string_view kNormal = "normal";
inline constexpr std::string_view kHard = "hard";
inline constexpr float kHardBlows = 1.5f;

/// Whether what a level tags with a difficulty is there on this one: without a tag, always; "normal" and "hard",
/// each on its own.
[[nodiscard]] bool OnDifficulty(std::string_view tagged, bool hard);

/// What a blow of some damage takes from the player on a difficulty, before armour.
[[nodiscard]] int BlowTaken(int damage, bool hard);

/// How someone plays, for counting a playthrough (ADR-0167). These are a model's guesses, not measures: what they
/// are worth is that the same players are sent through the house each time its numbers change.
struct PlayStyle {
    /// The share of shots that land.
    float accuracy = 0.7f;
    /// Of the handgun's shots that land on one of the dead, the share to the head.
    float heads = 0.2f;
    /// Of the shots that land on a creature with a hide, the share that finds a weak point.
    float weakPoints = 0.6f;
    /// Blows taken for each of the dead fought. A hound, which leaps, gives half as many again; a creature with a
    /// hide four times as many, over its fight; one of the dead walked round, half.
    float blows = 0.4f;
    /// The share of the dead that are fought: the others are walked round. What runs faster than the player, and
    /// what has a hide, is always fought.
    float fought = 1.0f;
    /// First aid is used at this health or under, or when the next blow of what is fought would kill.
    int healsAt = 40;
};

/// A creature in a room: its breed as it starts, and its health.
struct RoomCreature {
    const Breed* breed = nullptr;
    int health = 0;
};

/// What a room holds on a difficulty, as a playthrough finds it.
struct RoomStock {
    std::string room;
    int handgunBoxes = 0;
    int rifleBoxes = 0;
    int firstAid = 0;
    /// The rifle lies here, loaded.
    bool rifle = false;
    std::vector<RoomCreature> creatures;
    /// What the room holds is taken before its creatures are fought: a room made for one fight, which its
    /// creature starts once the player is well inside.
    bool suppliesFirst = false;
};

/// How a playthrough went.
struct Playthrough {
    enum class End { Finished, OutOfRounds, Dead };
    End end = End::Finished;
    /// Where it stopped, when it did not finish.
    std::string room;
    /// What is left at the end.
    int health = 0;
    int handgunRounds = 0;
    int rifleRounds = 0;
    int firstAid = 0;
    /// The fewest rounds in hand after a fight, both weapons together.
    int fewestRounds = 0;
    int handgunShots = 0;
    int rifleShots = 0;
    int blows = 0;
    int fought = 0;
    int avoided = 0;
    [[nodiscard]] bool Finished() const { return end == End::Finished; }
};

/// Counts a playthrough of rooms in the order they are walked: in each, its creatures are fought or walked round,
/// then what it holds is taken. The player starts as the game starts her. The handgun is used while it has rounds,
/// the rifle on what has a hide and when the handgun is empty. Shots and blows are counted by their averages:
/// nothing is thrown, the same style gives the same playthrough.
[[nodiscard]] Playthrough PlayThrough(std::span<const RoomStock> route, const PlayStyle& style, bool hard);

} // namespace sandbox
