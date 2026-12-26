// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Breeds.hpp"

#include <glm/trigonometric.hpp>

namespace sandbox {

namespace {

// The legacy demo's unit, in metres: the dead's reach was measured in it.
constexpr float kLegacyUnit = 0.35f;

// One of the dead without a leg (ADR-0222): it drags itself along the floor by its hands, a third as fast, and claws
// at the ankles.
constexpr Breed kCrawler{
    .radius = 0.3f,
    .height = 0.62f,
    .eye = 0.35f,
    .walkSpeed = 0.45f,
    .walkClipSpeed = 0.45f, // The "crawl" of scripts/make_dead_clips.py: 0.72 m in 1.6 s.
    .turnSpeed = glm::radians(80.0f),
    .reach = 1.15f,
    .damage = 8,
    .swing = 1.3f,
    .strikeAt = 0.45f,
    .cunning = false,
    .voicePitch = 0.9f,
    .ways = daidalos::navigation::WayBit(daidalos::navigation::NavWay::Crawl),
    .strength = 60.0f,
    .prone = true,
    .waits = "crawl_wait",
    .walks = "crawl",
    .strikes = "crawl_attack",
};

constexpr Breed kDead{
    .walkSpeed = 1.3f,
    .strollSpeed = 0.6f,
    // The hazmat zombie's walk clip: 1.4 m in 1.333 s, a little more with its stride.
    .walkClipSpeed = 1.4f / 1.333f * 1.1f,
    .reach = 4.0f * kLegacyUnit,
    // The lunge (ADR-0222): a metre and a half in under half a second, faster than she backs off, after a moment that
    // shows it coming. The factory's dead have no clip for it, and do not.
    .leapRange = 2.35f,
    .leapSpeed = 3.6f,
    .leapTime = 1.2f,
    .leapSprings = 0.33f,
    .leapLands = 0.68f,
    .leapBiteAt = 0.68f,
    .leapRest = 5.0f,
    .chargeFrom = 1.5f,
    .restsFor = 60.0f,
    .grabs = true,
    .bite = 7,
    .bangs = true,
    .ways = daidalos::navigation::kEveryWay,
    .legless = &kCrawler,
};

// The manor's dogs (ADR-0149): a hound 0.72 m at the shoulder, faster than the investigator runs (4.3 m/s), weaker
// than the dead. The wolf's clips (Quaternius) cover about 1 m a walk and 2.4 m a gallop.
constexpr Breed kDog{
    .radius = 0.4f,
    .height = 0.9f,
    .eye = 0.62f,
    .walkSpeed = 1.5f,
    .runSpeed = 5.5f,
    .walkClipSpeed = 1.0f / 1.07f,
    .runClipSpeed = 2.4f / 0.57f,
    .turnSpeed = glm::radians(360.0f),
    .reach = 1.1f,
    .damage = 10,
    .swing = 0.9f,
    .strikeAt = 0.45f,
    .health = 30,
    .leapRange = 4.0f,
    .leapSpeed = 6.5f,
    .leapTime = 0.93f,
    .leapBiteAt = 0.6f,
    .leapRest = 2.5f,
    .cunning = false,
    .voicePitch = 1.7f,
    .cry = "caption.dog_snarl",
    .groan = "caption.dog_growl",
};

// The manor's boss (ADR-0165): the master of the house, 2.4 m tall, in three breeds. He walks and swings his club
// arm; at two thirds of his health he also charges; at one third he strides, nearly twice as fast, and charges
// more often. His hide takes most of a shot: what counts is the three sacs grown through his skin. He never
// leaves the chapel. Who he hunts walks at 1.2 m/s and runs at 4.3: his charge is the only thing that outruns her,
// and he gathers himself long enough before it for her to step aside.
//
// His clips (Quaternius, on his long legs): the walk covers 2.19 m in 1.333 s, the jog 7.83 m in 0.933 s.
constexpr float kBossWalkClip = 2.191f / 1.333f;
constexpr float kBossRunClip = 7.826f / 0.933f;

constexpr Breed kBossEnraged{
    .radius = 0.5f,
    .height = 2.3f,
    .eye = 2.1f,
    .walkSpeed = 2.2f,
    .walkClipSpeed = kBossWalkClip,
    .runClipSpeed = kBossRunClip,
    .turnSpeed = glm::radians(170.0f),
    .reach = 2.1f,
    .damage = 35,
    .swing = 1.0f,
    .strikeAt = 0.5f,
    .health = 600,
    .leapRange = 11.0f,
    .leapSpeed = 8.5f,
    .leapTime = 1.7f,
    .leapSprings = 0.35f,
    .leapLands = 0.8f,
    .leapRest = 4.0f,
    .cunning = false,
    .voicePitch = 0.5f,
    .cry = "caption.boss_roar",
    .groan = "caption.boss_growl",
    .hide = 0.4f,
    .weakDamage = 1.5f,
    .weakRadius = 0.24f,
    .flinches = false,
    .nightSight = true,
    .charges = true,
    .chargeFrom = 4.5f,
    .winded = 1.4f,
    .leash = 9.5f,
};

constexpr Breed kBossCharging{
    .radius = 0.5f,
    .height = 2.3f,
    .eye = 2.1f,
    .walkSpeed = 1.4f,
    .walkClipSpeed = kBossWalkClip,
    .runClipSpeed = kBossRunClip,
    .turnSpeed = glm::radians(130.0f),
    .reach = 2.1f,
    .damage = 30,
    .swing = 1.2f,
    .strikeAt = 0.5f,
    .health = 600,
    .leapRange = 11.0f,
    .leapSpeed = 7.5f,
    .leapTime = 2.0f,
    .leapSprings = 0.4f,
    .leapLands = 0.85f,
    .leapRest = 6.0f,
    .cunning = false,
    .voicePitch = 0.55f,
    .cry = "caption.boss_roar",
    .groan = "caption.boss_growl",
    .hide = 0.4f,
    .weakDamage = 1.5f,
    .weakRadius = 0.24f,
    .flinches = false,
    .nightSight = true,
    .charges = true,
    .chargeFrom = 4.5f,
    .winded = 2.2f,
    .leash = 9.5f,
    .turnsAt = 200,
    .turnsInto = &kBossEnraged,
    .turning = 2.0f,
};

constexpr Breed kBoss{
    .radius = 0.5f,
    .height = 2.3f,
    .eye = 2.1f,
    .walkSpeed = 1.25f,
    .walkClipSpeed = kBossWalkClip,
    .runClipSpeed = kBossRunClip,
    .turnSpeed = glm::radians(110.0f),
    .reach = 2.1f,
    .damage = 30,
    .swing = 1.3f,
    .strikeAt = 0.5f,
    .health = 600,
    .cunning = false,
    .voicePitch = 0.6f,
    .cry = "caption.boss_roar",
    .groan = "caption.boss_growl",
    .hide = 0.4f,
    .weakDamage = 1.5f,
    .weakRadius = 0.24f,
    .flinches = false,
    .nightSight = true,
    .leash = 9.5f,
    .rouses = 2.6f,
    .turnsAt = 400,
    .turnsInto = &kBossCharging,
    .turning = 2.0f,
};

} // namespace

const Breed& BreedOf(std::string_view creature) {
    if (creature == "boss") {
        return kBoss;
    }
    return creature == "dog" ? kDog : kDead;
}

const Breed& BreedAt(const Breed& breed, int health) {
    const Breed* now = &breed;
    while (now->turnsInto != nullptr && health <= now->turnsAt) {
        now = now->turnsInto;
    }
    return *now;
}

int ChangesBetween(const Breed& first, const Breed& now) {
    int changes = 0;
    for (const Breed* breed = &first; breed != nullptr; breed = breed->turnsInto, ++changes) {
        if (breed == &now) {
            return changes;
        }
    }
    return 0;
}

float LeapPush(const Breed& breed, float share) {
    if (breed.leapTime <= 0.0f) {
        return 0.0f;
    }
    // A dog springs at a fifth of the leap and lands at seven tenths.
    return share >= breed.leapSprings && share <= breed.leapLands ? 1.0f : 0.0f;
}

} // namespace sandbox
