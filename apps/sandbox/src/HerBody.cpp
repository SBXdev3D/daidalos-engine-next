// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "HerBody.hpp"

#include <daidalos/logging/Log.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>

#include "Balance.hpp"
#include "Combat.hpp"
#include "Factory.hpp"

using namespace daidalos;

namespace sandbox {

namespace {

// How loud each is heard, over the level its files are made at.
constexpr std::array<float, game::kBreathKinds> kBreathVolumes{0.45f, 0.8f, 0.8f, 1.0f};
constexpr float kGaspVolume = 1.0f;
constexpr float kOutVolume = 0.8f;
// Her effort against what holds her (ADR-0238): a gasp, lower.
constexpr float kStrainVolume = 0.9f;
constexpr float kStrainPitch = 0.84f;
constexpr float kHeartVolume = 0.55f;
constexpr float kClothVolume = 1.0f;
constexpr float kKeysVolume = 0.7f;
// The share of it at a walk, and crouched.
constexpr float kWalkShare = 0.45f;
constexpr float kCrouchShare = 0.2f;
// A breath this quiet is stopped.
constexpr float kInaudible = 0.01f;
constexpr int kMost = 8;
constexpr float kLineVolume = 1.6f;
constexpr float kLineDucking = 0.35f;
// How near one of the dead must be for her to say she hears it, in meters.
constexpr float kHearsFrom = 6.0f;
constexpr float kHearsWithin = 11.0f;
// The fear under which nothing happens, and for how many seconds before she speaks of it.
constexpr float kCalm = 0.35f;
constexpr float kLongSilence = 150.0f;

/// One of them, never the same twice in a row.
void PlayOne(scene::Scene& scene, HerBody& her, const std::vector<audio::ClipHandle>& clips, std::size_t& last,
             float volume, float ducking = 0.0f, float pitch = 1.0f) {
    if (clips.empty() || volume <= 0.0f) {
        return;
    }
    last = clips.size() == 1 ? 0 : (last + 1 + (her.random() % (clips.size() - 1))) % clips.size();
    scene.Sounds().Play(clips[last], {.volume = volume, .ducking = ducking, .pitch = pitch});
}

/// A line's lips, or null when it has none.
std::shared_ptr<const animation::LipTrack> LipsOf(const std::filesystem::path& assets, const std::string& file) {
    std::ifstream stream(assets / file, std::ios::binary);
    if (!stream) {
        return nullptr;
    }
    const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    core::Result<animation::LipTrack> lips = animation::ParseLips(text, file);
    if (!lips) {
        DAI_LOG_WARNING("sandbox", "{}", core::Format(lips.error()));
        return nullptr;
    }
    return std::make_shared<const animation::LipTrack>(std::move(*lips));
}

/// What happened that she may speak of.
void Notice(HerBody& her, const Player& player, const Threat& threat, bool danger, float seconds) {
    if (danger && !her.danger) {
        her.remarks.Ask(game::Remark::Hurt, kSaysAfter);
    }
    her.danger = danger;
    const int reserve = player.weapons[static_cast<std::size_t>(player.weapon)].reserve;
    if (reserve == 0 && her.reserve > 0) {
        her.remarks.Ask(game::Remark::LastMagazine, kSaysAfter);
    }
    her.reserve = reserve;
    if (player.messageTime > her.messageTime && player.message.starts_with("message.locked")) {
        her.remarks.Ask(game::Remark::Locked, kSaysAfter * 0.5f);
    }
    her.messageTime = player.messageTime;
    // Near enough to be heard, too far to hold her breath for.
    if (threat.unaware && *threat.unaware > kHearsFrom && *threat.unaware < kHearsWithin) {
        her.remarks.Ask(game::Remark::Hears);
    }
    const bool nothing = player.fear < kCalm && threat.hunting == 0 && !threat.unaware;
    her.quiet = nothing ? her.quiet + seconds : 0.0f;
    if (her.quiet > kLongSilence) {
        her.quiet = 0.0f;
        her.remarks.Ask(game::Remark::Silence);
    }
}

/// Says it, with its subtitle. A line that has no file is not said.
void Speak(scene::Scene& scene, HerBody& her, game::Remark remark) {
    const auto index = static_cast<std::size_t>(remark);
    if (her.lines[index].empty()) {
        return;
    }
    PlayOne(scene, her, her.lines[index], her.lastLine[index], kLineVolume, kLineDucking);
    her.saying = her.lips[index][her.lastLine[index]];
    scene.ShowCaption({.text = std::format("subtitle.{}_{}", game::NameOf(remark), her.lastLine[index] + 1),
                       .speaker = "speaker.you",
                       .seconds = 3.0f});
}

} // namespace

void SetUpHerBody(scene::Scene& scene, ecs::Entity player, std::string_view voice) {
    if (voice.empty()) {
        return;
    }
    const auto load = [&](const std::string& name) {
        core::Result<audio::ClipHandle> clip = scene.Sounds().Load(std::format("{}/{}.wav", voice, name));
        return clip ? *clip : audio::ClipHandle{};
    };
    const auto all = [&](std::string_view name) {
        std::vector<audio::ClipHandle> clips;
        for (int index = 1; index <= kMost; ++index) {
            const audio::ClipHandle clip = load(std::format("{}_{}", name, index));
            if (clip.IsNull()) {
                break;
            }
            clips.push_back(clip);
        }
        return clips;
    };
    HerBody her;
    her.random.seed(scene.NextSeed());
    her.breaths = {load("breath_uneasy"), load("breath_afraid"), load("breath_hurt"), load("breath_run")};
    her.gasps = all("gasp");
    her.out = load("breath_out");
    her.heart = {load("heart_1"), load("heart_2")};
    her.cloth = all("cloth");
    her.keys = all("keys");
    for (std::size_t remark = 0; remark < game::kRemarks; ++remark) {
        const std::string_view name = game::NameOf(static_cast<game::Remark>(remark));
        her.lines[remark] = all(name);
        for (std::size_t line = 1; line <= her.lines[remark].size(); ++line) {
            her.lips[remark].push_back(LipsOf(scene.AssetRoot(), std::format("{}/{}_{}.lips.json", voice, name, line)));
        }
    }
    scene.World().Add<HerBody>(player, std::move(her));
}

void UpdateHerBody(scene::Scene& scene, ecs::Entity playerEntity, float seconds) {
    ecs::World& world = scene.World();
    HerBody* her = world.TryGet<HerBody>(playerEntity);
    if (her == nullptr) {
        return;
    }
    const Player& player = world.Get<Player>(playerEntity);
    const Threat threat = ZombieThreat(scene, player.feet);
    // From the start of Danger to her last breath.
    const bool danger = ConditionOf(player.health) == Condition::Danger;
    const float dying = 1.0f - (static_cast<float>(player.health) / static_cast<float>(kDangerHealth));
    const game::BodySigns signs =
        her->body.Update({.fear = player.fear,
                          .winded = player.winded,
                          .hurt = danger ? std::clamp(0.6f + (0.4f * dying), 0.0f, 1.0f) : 0.0f,
                          .startle = std::exchange(her->startle, 0.0f),
                          .nearest = threat.unaware,
                          .hunted = threat.hunting > 0,
                          .crouching = player.crouching,
                          .sheltered = InSafeRoom(player, player.feet),
                          .dead = player.dead},
                         seconds);
    her->tremble = signs.tremble;
    audio::SoundWorld& sounds = scene.Sounds();
    for (std::size_t kind = 0; kind < game::kBreathKinds; ++kind) {
        const float level = signs.breaths[kind];
        if (her->breaths[kind].IsNull()) {
            continue;
        }
        if (level < kInaudible) {
            sounds.Stop(std::exchange(her->breathing[kind], {}));
            continue;
        }
        if (!sounds.IsPlaying(her->breathing[kind])) {
            her->breathing[kind] = sounds.Play(her->breaths[kind], {.volume = 0.0f, .loop = true});
        }
        sounds.SetVolume(her->breathing[kind], kBreathVolumes[kind] * level);
    }
    if (!player.dead) {
        Notice(*her, player, threat, danger, seconds);
    }
    const bool canSpeak = !player.dead && threat.hunting == 0 && !her->body.HoldsBreath();
    if (const std::optional<game::Remark> said = her->remarks.Update(seconds, canSpeak)) {
        Speak(scene, *her, *said);
    }
    if (signs.gasps) {
        PlayOne(scene, *her, her->gasps, her->lastGasp, kGaspVolume);
    }
    if (signs.breathesOut) {
        sounds.Play(her->out, {.volume = kOutVolume});
    }
    if (signs.beats) {
        sounds.Play(her->heart[0], {.volume = kHeartVolume * signs.heart});
    }
    if (signs.beatsAfter) {
        sounds.Play(her->heart[1], {.volume = kHeartVolume * signs.heart});
    }
}

void RustleOnStep(scene::Scene& scene, ecs::Entity playerEntity) {
    ecs::World& world = scene.World();
    HerBody* her = world.TryGet<HerBody>(playerEntity);
    if (her == nullptr) {
        return;
    }
    const Player& player = world.Get<Player>(playerEntity);
    const float share = player.crouching ? kCrouchShare : player.running ? 1.0f : kWalkShare;
    PlayOne(scene, *her, her->cloth, her->lastCloth, kClothVolume * share);
    // One key alone makes no sound; a bunch does, at a walk or faster.
    const float bunch = std::clamp((static_cast<float>(player.keys.size()) - 1.0f) / 4.0f, 0.0f, 1.0f);
    PlayOne(scene, *her, her->keys, her->lastKeys, player.crouching ? 0.0f : kKeysVolume * share * bunch);
}

void StrainHerBody(scene::Scene& scene, ecs::Entity player, float strength) {
    if (HerBody* her = scene.World().TryGet<HerBody>(player)) {
        PlayOne(scene, *her, her->gasps, her->lastGasp, kStrainVolume * strength, 0.0f, kStrainPitch);
    }
}

void SilenceHerBody(scene::Scene& scene, ecs::Entity player) {
    if (HerBody* her = scene.World().TryGet<HerBody>(player)) {
        for (audio::VoiceHandle& voice : her->breathing) {
            scene.Sounds().Stop(std::exchange(voice, {}));
        }
    }
}

} // namespace sandbox
