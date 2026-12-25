// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Balance.hpp"

#include <game/world/Inventory.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "Breeds.hpp"
#include "Combat.hpp"
#include "Factory.hpp"
#include "Wounds.hpp"

namespace sandbox {

namespace {

// Metres a second the player runs: what runs faster cannot be left behind.
constexpr float kPlayerRuns = 4.3f;
// What moves fast is harder to hit, and gives more blows; what has a hide gives its blows over a long fight.
constexpr float kFastAim = 0.8f;
constexpr float kFastBlows = 1.5f;
constexpr float kHideBlows = 4.0f;
constexpr float kAvoidedBlows = 0.5f;

// The player through a playthrough: what she has, and how it went so far.
struct Walk {
    const PlayStyle& style;
    bool hard;
    int firstAidHeals;
    Playthrough result;
    bool hasRifle = false;
    // Blows not yet taken: the shares of one that the creatures met so far add up to.
    float owed = 0.0f;
    // The dead not yet walked round, likewise.
    float avoiding = 0.0f;
    float finishing = 0.0f;

    void Heal(int worstBlow) {
        const int under = std::max(style.healsAt, BlowTaken(worstBlow, hard));
        while (result.health <= under && result.firstAid > 0) {
            --result.firstAid;
            result.health = std::min(result.health + firstAidHeals, kMaxHealth);
        }
    }

    // Takes the blows owed, each of this damage; false when one kills.
    [[nodiscard]] bool TakeBlows(int damage) {
        while (owed >= 1.0f) {
            owed -= 1.0f;
            ++result.blows;
            result.health -= BlowTaken(damage, hard);
            if (result.health <= 0) {
                return false;
            }
            Heal(damage);
        }
        return true;
    }

    void Take(const RoomStock& room) {
        result.handgunRounds += room.handgunBoxes * kHandgunAmmoBonus;
        result.rifleRounds += room.rifleBoxes * kRifleAmmoBonus;
        if (room.rifle && !hasRifle) {
            hasRifle = true;
            result.rifleRounds += NumbersOf(WeaponKind::Rifle).magazine;
        }
        result.firstAid += room.firstAid;
    }

    // One of the dead lies with its head on, which its shots dealt this much to: she stops it for good, or meets it
    // again (ADR-0221).
    [[nodiscard]] bool Leave(const Breed& breed, float headTaken) {
        finishing += style.finishes;
        if (finishing >= 1.0f - 1.0e-4f) {
            float left = SeverDamage(BodyPart::Head) - headTaken;
            while (left > 0.0f) {
                const bool rifle = result.handgunRounds == 0;
                if (rifle && (!hasRifle || result.rifleRounds == 0)) {
                    break; // Nothing to stop it with: it is left there, and the next one is the one to finish.
                }
                left -= static_cast<float>(NumbersOf(rifle ? WeaponKind::Rifle : WeaponKind::Handgun).damage) *
                        ZoneDamage(BodyZone::Head);
                --(rifle ? result.rifleRounds : result.handgunRounds);
                ++(rifle ? result.rifleShots : result.handgunShots);
            }
            if (left <= 0.0f) {
                finishing -= 1.0f;
                ++result.stopped;
                return true;
            }
        }
        owed += style.blows * kAvoidedBlows;
        if (!TakeBlows(breed.damage)) {
            result.end = Playthrough::End::Dead;
            return false;
        }
        return true;
    }

    // Fights a creature to its end; false when the playthrough ends there.
    [[nodiscard]] bool Fight(const RoomCreature& creature) {
        const Breed& breed = *creature.breed;
        const bool hide = breed.weakDamage > 0.0f;
        const bool fast = breed.runSpeed > kPlayerRuns;
        const float aim = style.accuracy * (fast ? kFastAim : 1.0f);
        const float blows = style.blows * (hide ? kHideBlows : fast ? kFastBlows : 1.0f);
        const auto whole = static_cast<float>(std::max(creature.health, 1));
        float left = static_cast<float>(creature.health);
        float headTaken = 0.0f;
        ++result.fought;
        while (left > 0.0f) {
            const bool rifle = hasRifle && result.rifleRounds > 0 && (hide || result.handgunRounds == 0);
            if (!rifle && result.handgunRounds == 0) {
                result.end = Playthrough::End::OutOfRounds;
                return false;
            }
            const auto damage = static_cast<float>(NumbersOf(rifle ? WeaponKind::Rifle : WeaponKind::Handgun).damage);
            float dealt = damage;
            if (hide) {
                dealt *= (style.weakPoints * breed.weakDamage) + ((1.0f - style.weakPoints) * breed.hide);
            } else if (!rifle && !fast) {
                dealt *= 1.0f + ((ZoneDamage(BodyZone::Head) - 1.0f) * style.heads);
                headTaken += damage * ZoneDamage(BodyZone::Head) * style.heads * aim;
            }
            const float before = left;
            left -= dealt * aim;
            if (rifle) {
                --result.rifleRounds;
                ++result.rifleShots;
            } else {
                --result.handgunRounds;
                ++result.handgunShots;
            }
            if (hide) {
                // Its blows come as the fight goes, each as hard as it strikes at that health.
                owed += blows * (before - std::max(left, 0.0f)) / whole;
                const int health = std::max(static_cast<int>(std::ceil(left)), 1);
                if (!TakeBlows(BreedAt(breed, health).damage)) {
                    result.end = Playthrough::End::Dead;
                    return false;
                }
            }
        }
        if (!hide) {
            owed += blows;
            if (!TakeBlows(breed.damage)) {
                result.end = Playthrough::End::Dead;
                return false;
            }
        }
        const bool risesAgain = breed.restsFor > 0.0f && headTaken < SeverDamage(BodyPart::Head);
        if (risesAgain && !Leave(breed, headTaken)) {
            return false;
        }
        result.fewestRounds = std::min(result.fewestRounds, result.handgunRounds + result.rifleRounds);
        return true;
    }

    // Meets a creature: fights it, or walks round it; false when the playthrough ends there.
    [[nodiscard]] bool Meet(const RoomCreature& creature) {
        const Breed& breed = *creature.breed;
        const bool mustFight = breed.weakDamage > 0.0f || breed.runSpeed > kPlayerRuns;
        if (!mustFight) {
            avoiding += 1.0f - style.fought;
            if (avoiding >= 1.0f - 1.0e-4f) {
                avoiding -= 1.0f;
                ++result.avoided;
                owed += style.blows * kAvoidedBlows;
                if (!TakeBlows(breed.damage)) {
                    result.end = Playthrough::End::Dead;
                    return false;
                }
                return true;
            }
        }
        return Fight(creature);
    }
};

} // namespace

int BlowTaken(int damage, bool hard) {
    return hard ? static_cast<int>(std::ceil(static_cast<float>(damage) * kHardBlows)) : damage;
}

Playthrough PlayThrough(std::span<const RoomStock> route, const PlayStyle& style, bool hard) {
    const game::ItemDef* firstAid = game::FindItem("first_aid");
    const Player start;
    Walk walk{.style = style, .hard = hard, .firstAidHeals = firstAid != nullptr ? firstAid->amount : 0, .result = {}};
    walk.result.health = start.health;
    walk.result.handgunRounds = start.weapons[static_cast<std::size_t>(WeaponKind::Handgun)].magazine;
    walk.result.fewestRounds = walk.result.handgunRounds;
    for (const RoomStock& room : route) {
        int worst = 0;
        for (const RoomCreature& creature : room.creatures) {
            worst = std::max(worst, BreedAt(*creature.breed, 1).damage);
        }
        if (room.suppliesFirst) {
            walk.Take(room);
            walk.Heal(worst);
        }
        for (const RoomCreature& creature : room.creatures) {
            if (!walk.Meet(creature)) {
                walk.result.room = room.room;
                return walk.result;
            }
        }
        if (!room.suppliesFirst) {
            walk.Take(room);
        }
        walk.Heal(0);
    }
    return walk.result;
}

} // namespace sandbox
