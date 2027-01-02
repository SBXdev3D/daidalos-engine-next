// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Face.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/scene/Components.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <utility>

#include "JsonTree.hpp"

namespace daidalos::animation {

namespace {

constexpr std::string_view kModule = "animation";

/// A blink: seconds to close, closed, and to open again.
constexpr float kCloses = 0.07f;
constexpr float kShut = 0.03f;
constexpr float kOpens = 0.17f;
constexpr float kBlinkLeast = 1.6f;
constexpr float kBlinkMost = 6.0f;
/// Eyes that jump further than this blink on the way, half the time.
constexpr float kFarLook = 0.3f;
/// How fast eyes jump, per second, and how far they stray, in radians.
constexpr float kJump = 42.0f;
constexpr glm::vec2 kStray{0.035f, 0.018f};
/// How much an expression wavers: no face holds still.
constexpr float kWavers = 0.10f;
/// How fast a mouth starts to speak and comes back to its expression, per second.
constexpr float kSpeaks = 14.0f;
/// The springs of a face are this close after the seconds they are given: e^-x (1 + x) is a twentieth.
constexpr float kSettles = 4.75f;

using scene::detail::Json;
using scene::detail::JsonArray;
using scene::detail::JsonObject;

/// Reads a file's tree, naming the file and where in it in errors.
struct Reader {
    std::string_view file;
    std::string where;

    [[nodiscard]] tl::unexpected<core::Error> Invalid(std::string_view key, std::string_view what) const {
        return core::MakeError(core::ErrorCode::ParseError, kModule,
                               std::format("{}: {}\"{}\" {}", file, where, key, what));
    }
    [[nodiscard]] core::Result<float> Number(const Json& json, std::string_view key, float least, float most) const {
        const double* number = std::get_if<double>(&json.value);
        if (number == nullptr || *number < least || *number > most) {
            return Invalid(key, std::format("must be a number from {} to {}", least, most));
        }
        return static_cast<float>(*number);
    }
    [[nodiscard]] core::Result<const JsonObject*> Object(const Json& json, std::string_view key) const {
        const auto* object = std::get_if<JsonObject>(&json.value);
        if (object == nullptr) {
            return Invalid(key, "must be an object");
        }
        return object;
    }
};

core::Result<FaceShape> ReadShape(const Reader& reader, const Json& json, std::string_view name) {
    DAI_TRY_ASSIGN(const JsonObject* object, reader.Object(json, name));
    const Reader inside{reader.file, std::format("{}\"{}\": ", reader.where, name)};
    FaceShape shape;
    for (const auto& [key, value] : *object) {
        if (key == "units") {
            DAI_TRY_ASSIGN(const JsonObject* units, inside.Object(value, key));
            for (const auto& [unit, amount] : *units) {
                DAI_TRY_ASSIGN(const float read, inside.Number(amount, unit, -2.0f, 2.0f));
                shape.units.emplace_back(unit, read);
            }
        } else if (key == "holds") {
            DAI_TRY_ASSIGN(shape.holds, inside.Number(value, key, 0.0f, 1.0f));
        } else if (key == "blinks") {
            DAI_TRY_ASSIGN(shape.blinks, inside.Number(value, key, 0.0f, 10.0f));
        } else {
            return inside.Invalid(key, "is not a known key");
        }
    }
    return shape;
}

core::Result<std::map<std::string, FaceShape, std::less<>>> ReadShapes(const Reader& reader, const Json& json,
                                                                       std::string_view key) {
    DAI_TRY_ASSIGN(const JsonObject* object, reader.Object(json, key));
    const Reader inside{reader.file, std::format("{}: ", key)};
    std::map<std::string, FaceShape, std::less<>> shapes;
    for (const auto& [name, value] : *object) {
        DAI_TRY_ASSIGN(FaceShape shape, ReadShape(inside, value, name));
        shapes.emplace(name, std::move(shape));
    }
    return shapes;
}

/// From 0 to 1 and back, with no corner.
float Smooth(float from, float to, float at) {
    return glm::smoothstep(from, to, at);
}

bool IsOfTheMouth(std::string_view unit) {
    return unit.starts_with("mouth") || unit.starts_with("jaw") || unit.starts_with("tongue") ||
           unit.starts_with("cheekPuff");
}

} // namespace

core::Result<FaceSet> ParseFace(std::string_view json, std::string_view name) {
    DAI_TRY_ASSIGN(const Json root, scene::detail::ParseJson(json, name));
    const Reader reader{name, ""};
    DAI_TRY_ASSIGN(const JsonObject* object, reader.Object(root, "file"));
    FaceSet set;
    for (const auto& [key, value] : *object) {
        if (key == "expressions") {
            DAI_TRY_ASSIGN(set.expressions, ReadShapes(reader, value, key));
        } else if (key == "visemes") {
            DAI_TRY_ASSIGN(set.visemes, ReadShapes(reader, value, key));
        } else if (key == "halves") {
            DAI_TRY_ASSIGN(const JsonObject* halves, reader.Object(value, key));
            for (const auto& [unit, half] : *halves) {
                const auto* text = std::get_if<std::string>(&half.value);
                if (text == nullptr) {
                    return Reader{name, "halves: "}.Invalid(unit, "must be the name of a target");
                }
                set.halves.emplace_back(unit, *text);
            }
        } else if (key == "gazeDegrees") {
            DAI_TRY_ASSIGN(const float degrees, reader.Number(value, key, 1.0f, 90.0f));
            set.gaze = glm::radians(degrees);
        } else if (key == "downCloses") {
            DAI_TRY_ASSIGN(set.downCloses, reader.Number(value, key, 0.0f, 1.0f));
        } else {
            return reader.Invalid(key, "is not a known key");
        }
    }
    return set;
}

core::Result<LipTrack> ParseLips(std::string_view json, std::string_view name) {
    DAI_TRY_ASSIGN(const Json root, scene::detail::ParseJson(json, name));
    const Reader reader{name, ""};
    const auto* array = std::get_if<JsonArray>(&root.value);
    if (array == nullptr) {
        return reader.Invalid("file", "must be a list of [seconds, viseme, strength]");
    }
    LipTrack track;
    for (const Json& item : *array) {
        const Reader inside{name, std::format("key {}: ", track.size())};
        const auto* fields = std::get_if<JsonArray>(&item.value);
        if (fields == nullptr || fields->size() != 3) {
            return inside.Invalid("key", "must be [seconds, viseme, strength]");
        }
        LipKey key;
        DAI_TRY_ASSIGN(key.time, inside.Number((*fields)[0], "seconds", 0.0f, 3600.0f));
        const auto* viseme = std::get_if<std::string>(&(*fields)[1].value);
        if (viseme == nullptr) {
            return inside.Invalid("viseme", "must be a string");
        }
        key.viseme = *viseme;
        DAI_TRY_ASSIGN(key.strength, inside.Number((*fields)[2], "strength", 0.0f, 2.0f));
        if (!track.empty() && key.time < track.back().time) {
            return inside.Invalid("seconds", "must not be before the last key's");
        }
        track.push_back(std::move(key));
    }
    return track;
}

Face::Face(const FaceSet& set, std::span<const std::string> targets, std::uint32_t seed)
    : m_gaze(set.gaze), m_downCloses(set.downCloses), m_chance(seed * 2654435761u | 1u) {
    m_units.resize(targets.size());
    m_said.resize(targets.size());
    for (std::size_t at = 0; at < targets.size(); ++at) {
        Unit& unit = m_units[at];
        unit.mouth = IsOfTheMouth(targets[at]);
        unit.opens = targets[at].starts_with("eyeWide") || targets[at].starts_with("eyeSquint");
        unit.pace = Random(0.8f, 1.25f);
        unit.phase = Random(0.0f, glm::two_pi<float>());
        unit.rate = Random(0.9f, 2.2f);
    }
    for (const auto& [name, shape] : set.expressions) {
        m_expressions.emplace(name, Resolve(shape, targets));
    }
    for (const auto& [name, shape] : set.visemes) {
        m_visemes.emplace(name, Resolve(shape, targets));
    }
    const auto find = [&targets](std::string_view name) -> std::optional<std::size_t> {
        const auto found = std::ranges::find(targets, name);
        return found != targets.end() ? std::optional(static_cast<std::size_t>(found - targets.begin())) : std::nullopt;
    };
    for (const auto& [whole, half] : set.halves) {
        const std::optional<std::size_t> from = find(whole);
        const std::optional<std::size_t> to = find(half);
        if (from.has_value() && to.has_value()) {
            m_halves.emplace_back(*from, *to);
        }
    }
    for (std::size_t side = 0; side < m_eyes.size(); ++side) {
        const std::string_view end = side == 0 ? "Left" : "Right";
        m_eyes[side] = {.blink = find(std::format("eyeBlink{}", end)),
                        .up = find(std::format("eyeLookUp{}", end)),
                        .down = find(std::format("eyeLookDown{}", end)),
                        .in = find(std::format("eyeLookIn{}", end)),
                        .out = find(std::format("eyeLookOut{}", end))};
    }
    m_untilBlink = Random(0.3f, kBlinkMost);
}

float Face::Random(float least, float most) {
    m_chance ^= m_chance << 13;
    m_chance ^= m_chance >> 17;
    m_chance ^= m_chance << 5;
    return least + (most - least) * static_cast<float>(m_chance >> 8) / static_cast<float>(1u << 24);
}

Face::Shape Face::Resolve(const FaceShape& shape, std::span<const std::string> targets) const {
    Shape made{.units = {}, .holds = shape.holds, .blinks = shape.blinks};
    for (const auto& [name, amount] : shape.units) {
        const auto whole = std::ranges::find(targets, name);
        if (whole != targets.end()) {
            made.units.emplace_back(static_cast<std::size_t>(whole - targets.begin()), amount);
            continue;
        }
        for (const std::string_view side : {"Left", "Right"}) {
            const auto found = std::ranges::find(targets, std::format("{}{}", name, side));
            if (found != targets.end()) {
                made.units.emplace_back(static_cast<std::size_t>(found - targets.begin()), amount);
            }
        }
    }
    return made;
}

bool Face::Knows(std::string_view expression) const {
    return m_expressions.contains(expression);
}

void Face::Wear(std::span<const Worn> expressions, float seconds) {
    for (Unit& unit : m_units) {
        unit.wanted = 0.0f;
    }
    float blinks = 0.0f;
    float whole = 0.0f;
    for (const Worn& worn : expressions) {
        const auto found = m_expressions.find(worn.expression);
        if (found == m_expressions.end() || worn.amount <= 0.0f) {
            continue;
        }
        for (const auto& [unit, amount] : found->second.units) {
            m_units[unit].wanted += amount * worn.amount;
        }
        blinks += found->second.blinks * worn.amount;
        whole += worn.amount;
    }
    m_blinkRate = whole > 1.0f ? blinks / whole : blinks + (1.0f - whole);
    m_seconds = std::max(seconds, 1.0e-3f);
}

void Face::Say(std::shared_ptr<const LipTrack> lips, float time) {
    m_lips = std::move(lips);
    m_lipTime = time;
}

void Face::Blink() {
    if (m_blinking < 0.0f) {
        m_blinking = 0.0f;
        ++m_blinks;
    }
}

float Face::Lids() const {
    if (m_blinking < 0.0f) {
        return 0.0f;
    }
    return m_blinking < kCloses + kShut ? Smooth(0.0f, kCloses, m_blinking)
                                        : 1.0f - Smooth(kCloses + kShut, kCloses + kShut + kOpens, m_blinking);
}

void Face::MoveEyes(float delta) {
    if (m_blinking >= 0.0f) {
        m_blinking += delta;
        if (m_blinking > kCloses + kShut + kOpens) {
            m_blinking = -1.0f;
        }
    }
    m_untilBlink -= delta * m_blinkRate;
    if (m_untilBlink <= 0.0f) {
        Blink();
        // Now and then twice in a row.
        m_untilBlink = Random(0.0f, 1.0f) < 0.15f ? 0.4f : Random(kBlinkLeast, kBlinkMost);
    }
    m_untilStray -= delta;
    if (m_untilStray <= 0.0f) {
        m_stray =
            Random(0.0f, 1.0f) < 0.35f ? glm::vec2(0.0f) : kStray * glm::vec2(Random(-1.0f, 1.0f), Random(-1.0f, 1.0f));
        m_untilStray = Random(0.35f, 2.2f);
    }
    const glm::vec2 to = m_look + m_stray;
    if (glm::distance(to, m_eyesAt) > kFarLook && m_blinking < 0.0f && Random(0.0f, 1.0f) < 0.5f) {
        Blink();
        m_untilBlink = std::max(m_untilBlink, kBlinkLeast);
    }
    m_eyesAt = glm::mix(to, m_eyesAt, std::exp(-kJump * delta));
}

void Face::Speak(float delta, std::span<float> weights) {
    std::ranges::fill(m_said, 0.0f);
    float holds = 0.0f;
    if (m_lips != nullptr) {
        m_lipTime += delta;
        const auto after = std::ranges::upper_bound(*m_lips, m_lipTime, {}, &LipKey::time);
        const auto add = [&](const LipKey& key, float share) {
            const auto found = m_visemes.find(key.viseme);
            if (found == m_visemes.end()) {
                return;
            }
            for (const auto& [unit, amount] : found->second.units) {
                m_said[unit] += amount * key.strength * share;
            }
            holds += found->second.holds * share;
        };
        if (after == m_lips->end()) {
            m_lips = nullptr;
        } else if (after != m_lips->begin()) {
            const float share = Smooth(std::prev(after)->time, after->time, m_lipTime);
            add(*std::prev(after), 1.0f - share);
            add(*after, share);
        }
    }
    m_speaking = glm::mix(m_lips != nullptr ? 1.0f : 0.0f, m_speaking, std::exp(-kSpeaks * delta));
    // A mouth that speaks keeps some of its expression, and gives all of it up for what closes the lips.
    const float kept = 1.0f - std::clamp(0.35f * m_speaking + 0.65f * holds, 0.0f, 1.0f);
    for (std::size_t at = 0; at < m_units.size(); ++at) {
        if (m_units[at].mouth) {
            weights[at] = weights[at] * kept + m_said[at];
        }
    }
}

void Face::Update(float delta, std::span<float> weights) {
    if (weights.size() != m_units.size()) {
        return;
    }
    m_time += delta;
    for (std::size_t at = 0; at < m_units.size(); ++at) {
        Unit& unit = m_units[at];
        const float pull = kSettles / (m_seconds * unit.pace);
        const float off = unit.now - unit.wanted;
        const float push = (unit.speed + pull * off) * delta;
        const float left = std::exp(-pull * delta);
        unit.now = unit.wanted + (off + push) * left;
        unit.speed = (unit.speed - pull * push) * left;
        const float waver = std::sin(unit.rate * m_time + unit.phase) + 0.6f * std::sin(2.7f * unit.rate * m_time);
        weights[at] = unit.now * (1.0f + kWavers * 0.6f * waver);
    }
    Speak(delta, weights);
    MoveEyes(delta);

    const float lids = Lids();
    const glm::vec2 look = glm::clamp(m_eyesAt / m_gaze, glm::vec2(-1.0f), glm::vec2(1.0f));
    for (std::size_t at = 0; at < m_units.size(); ++at) {
        if (m_units[at].opens) {
            weights[at] *= 1.0f - lids;
        }
    }
    for (std::size_t side = 0; side < m_eyes.size(); ++side) {
        const Eye& eye = m_eyes[side];
        const auto give = [&weights](std::optional<std::size_t> unit, float amount) {
            if (unit.has_value()) {
                weights[*unit] += std::max(amount, 0.0f);
            }
        };
        // To its left is outwards for the left eye, and inwards for the right.
        const float out = side == 0 ? look.x : -look.x;
        give(eye.out, out);
        give(eye.in, -out);
        give(eye.up, look.y);
        give(eye.down, -look.y);
        if (eye.blink.has_value()) {
            float& blink = weights[*eye.blink];
            blink = std::min(glm::mix(std::max(blink, 0.0f), 1.0f, lids),
                             1.0f - m_downCloses * std::clamp(-look.y, 0.0f, 1.0f));
        }
    }
    for (const auto& [whole, half] : m_halves) {
        const float amount = std::clamp(weights[whole], 0.0f, 1.0f);
        weights[half] = 4.0f * amount * (1.0f - amount);
    }
}

bool GiveFace(ecs::World& world, ecs::Entity model, const FaceSet& set, std::uint32_t seed) {
    const scene::MorphWeights* weights = world.TryGet<scene::MorphWeights>(model);
    if (weights == nullptr) {
        return false;
    }
    world.Add<Face>(model, Face(set, weights->names, seed));
    return true;
}

void UpdateFaces(ecs::World& world, float delta) {
    world.Each<Face, scene::MorphWeights>(
        [delta](ecs::Entity, Face& face, scene::MorphWeights& weights) { face.Update(delta, weights.now); });
}

} // namespace daidalos::animation
