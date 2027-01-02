// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/ecs/Entity.hpp>

#include <glm/vec2.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// A face that lives (ADR-0245): it wears expressions, blinks, glances about and speaks, each made of amounts of the
// model's morph targets.
namespace daidalos::animation {

/// Something a face does: how much of each morph target, by name. A name that the model has for each side alone,
/// "browDown" for "browDownLeft" and "browDownRight", is both.
struct FaceShape {
    std::vector<std::pair<std::string, float>> units;
    /// How much of its expression a mouth gives up to say it: lips that close on a "p" close all the way.
    float holds = 0.0f;
    /// How often it blinks with this expression: 1 is as at rest.
    float blinks = 1.0f;
};

/// What a model's face can do, from a file of its own beside the model.
struct FaceSet {
    std::map<std::string, FaceShape, std::less<>> expressions;
    std::map<std::string, FaceShape, std::less<>> visemes;
    /// A target that turns or folds is drawn straight from rest to its end, and leaves the true path in between. Each
    /// of these has another target that is all of the way back half way along.
    std::vector<std::pair<std::string, std::string>> halves;
    /// The angle of a look whose target is at 1, in radians.
    float gaze = 0.44f;
    /// How much of a blink a look all the way down has closed already.
    float downCloses = 0.0f;
};

/// Parses a face's JSON. Errors name the file, where in it, and the key.
[[nodiscard]] core::Result<FaceSet> ParseFace(std::string_view json, std::string_view name);

/// One thing a mouth says, and when it is most so, in seconds from the sound's start.
struct LipKey {
    float time = 0.0f;
    std::string viseme;
    float strength = 1.0f;
};
using LipTrack = std::vector<LipKey>;

/// Parses a line's lips, beside its sound: what scripts/make_lips.py writes.
[[nodiscard]] core::Result<LipTrack> ParseLips(std::string_view json, std::string_view name);

/// An expression, and how much of it.
struct Worn {
    std::string_view expression;
    float amount = 1.0f;
};

/// ECS component beside a model's MorphWeights.
class Face {
public:
    /// The face of a model that has these targets. What the set has and the model does not is left out.
    Face(const FaceSet& set, std::span<const std::string> targets, std::uint32_t seed = 1);

    /// What it turns to, in about that many seconds: a mixture of expressions, each one it knows. None is its face at
    /// rest.
    void Wear(std::span<const Worn> expressions, float seconds = 0.35f);
    void Wear(std::string_view expression, float seconds = 0.35f) { Wear(std::array{Worn{expression, 1.0f}}, seconds); }
    [[nodiscard]] bool Knows(std::string_view expression) const;

    /// Where it looks, in radians to its left and up from straight ahead. The eyes jump there, and never rest quite
    /// still.
    void LookAt(glm::vec2 angles) { m_look = angles; }
    /// Says something, from that many seconds in: again with the sound's own time, to stay with it.
    void Say(std::shared_ptr<const LipTrack> lips, float time = 0.0f);
    void Hush() { m_lips = nullptr; }
    [[nodiscard]] bool Speaks() const { return m_lips != nullptr; }
    /// Closes its eyes for a moment.
    void Blink();

    /// Time goes by; the weight of each of the model's targets, in their order.
    void Update(float delta, std::span<float> weights);

    /// How far its lids are closed by a blink, from 0 to 1, and how many times it has blinked.
    [[nodiscard]] float Lids() const;
    [[nodiscard]] int Blinks() const { return m_blinks; }

private:
    using Units = std::vector<std::pair<std::size_t, float>>;
    struct Shape {
        Units units;
        float holds = 0.0f;
        float blinks = 1.0f;
    };
    /// One of the model's targets: how it goes to where its expression wants it, and what part of the face it is.
    struct Unit {
        float wanted = 0.0f;
        float now = 0.0f;
        float speed = 0.0f;
        /// Each part of a face has its own pace, and wavers on its own.
        float pace = 1.0f;
        float phase = 0.0f;
        float rate = 1.0f;
        bool mouth = false;
        bool opens = false;
    };
    struct Eye {
        std::optional<std::size_t> blink, up, down, in, out;
    };

    [[nodiscard]] float Random(float least, float most);
    [[nodiscard]] Shape Resolve(const FaceShape& shape, std::span<const std::string> targets) const;
    void MoveEyes(float delta);
    void Speak(float delta, std::span<float> weights);

    std::vector<Unit> m_units;
    std::map<std::string, Shape, std::less<>> m_expressions;
    std::map<std::string, Shape, std::less<>> m_visemes;
    std::vector<std::pair<std::size_t, std::size_t>> m_halves;
    /// Its left eye, and its right.
    std::array<Eye, 2> m_eyes;
    std::vector<float> m_said;
    float m_gaze = 0.44f;
    float m_downCloses = 0.0f;
    float m_seconds = 0.35f;
    float m_blinkRate = 1.0f;
    float m_time = 0.0f;

    float m_untilBlink = 2.0f;
    float m_blinking = -1.0f;
    int m_blinks = 0;

    glm::vec2 m_look{0.0f};
    glm::vec2 m_stray{0.0f};
    glm::vec2 m_eyesAt{0.0f};
    float m_untilStray = 0.5f;

    std::shared_ptr<const LipTrack> m_lips;
    float m_lipTime = 0.0f;
    float m_speaking = 0.0f;

    /// When it blinks and where its eyes stray, by chance.
    std::uint32_t m_chance = 1;
};

} // namespace daidalos::animation

namespace daidalos::ecs {
class World;
}

namespace daidalos::animation {

/// Gives a model a face: false when it has no morph targets.
bool GiveFace(ecs::World& world, ecs::Entity model, const FaceSet& set, std::uint32_t seed = 1);
/// Every Face of the world shapes its model: writes the MorphWeights beside it.
void UpdateFaces(ecs::World& world, float delta);

} // namespace daidalos::animation
