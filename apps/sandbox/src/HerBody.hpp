// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Face.hpp>
#include <daidalos/audio/Audio.hpp>
#include <daidalos/ecs/Entity.hpp>
#include <daidalos/scene/Scene.hpp>

#include <game/Body.hpp>
#include <game/Remarks.hpp>
#include <glm/vec2.hpp>

#include <array>
#include <cstddef>
#include <memory>
#include <random>
#include <string_view>
#include <vector>

// The player's body, heard (ADR-0236): what game::Body decides, played with the sounds of her voice's directory.
namespace sandbox {

/// ECS component on the player: the sounds her body makes. Those a voice lacks are not heard.
struct HerBody {
    game::Body body;
    std::array<daidalos::audio::ClipHandle, game::kBreathKinds> breaths;
    std::array<daidalos::audio::VoiceHandle, game::kBreathKinds> breathing;
    std::vector<daidalos::audio::ClipHandle> gasps;
    daidalos::audio::ClipHandle out;
    /// The stronger beat of her heart, and the one after it.
    std::array<daidalos::audio::ClipHandle, 2> heart;
    std::vector<daidalos::audio::ClipHandle> cloth;
    std::vector<daidalos::audio::ClipHandle> keys;
    std::size_t lastGasp = 0;
    std::size_t lastCloth = 0;
    std::size_t lastKeys = 0;
    /// What startled her since the last step.
    float startle = 0.0f;
    glm::vec2 tremble{0.0f};
    /// What she says by herself, by game::Remark: the lines its files have, each with its subtitle.
    game::Remarks remarks;
    std::array<std::vector<daidalos::audio::ClipHandle>, game::kRemarks> lines;
    std::array<std::size_t, game::kRemarks> lastLine{};
    /// The lips of each line, from the file beside its sound (ADR-0245), or null; and those of the line she has just
    /// begun, until a face takes them.
    std::array<std::vector<std::shared_ptr<const daidalos::animation::LipTrack>>, game::kRemarks> lips;
    std::shared_ptr<const daidalos::animation::LipTrack> saying;
    /// What she speaks of, as it was last step: her condition, the rounds left, a door that would not open, and the
    /// seconds since anything happened.
    bool danger = false;
    int reserve = 0;
    float messageTime = 0.0f;
    float quiet = 0.0f;
    std::minstd_rand random; // NOSONAR: which sound is next, not a secret.

    /// Whether her own heart is heard, and the score's is not.
    [[nodiscard]] bool HasHeart() const { return !heart[0].IsNull(); }
};

/// Seconds from what startles her to what she says of it.
inline constexpr float kSaysAfter = 1.6f;

/// Loads what a voice's directory has of it: breath_uneasy.wav, breath_afraid.wav, breath_hurt.wav, breath_run.wav,
/// breath_out.wav, gasp_<n>.wav, heart_1.wav, heart_2.wav, cloth_<n>.wav,
/// keys_<n>.wav, and what she says: <remark>_<n>.wav, with the text subtitle.<remark>_<n>, and her lips,
/// <remark>_<n>.lips.json.
void SetUpHerBody(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, std::string_view voice);

/// Breath, heart and hand, on every frame.
void UpdateHerBody(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, float seconds);

/// She has made a step: her clothes, and the keys she carries.
void RustleOnStep(daidalos::scene::Scene& scene, daidalos::ecs::Entity player);

/// Her effort against what holds her (ADR-0238), as strong as from 0 to 1.
void StrainHerBody(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, float strength);

/// All of it stops at once: she is dead.
void SilenceHerBody(daidalos::scene::Scene& scene, daidalos::ecs::Entity player);

} // namespace sandbox
