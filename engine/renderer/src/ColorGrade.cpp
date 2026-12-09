// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "daidalos/renderer/ColorGrade.hpp"

#include <glm/common.hpp>
#include <glm/exponential.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

// The same functions as shaders/ColorGrade.slang, step for step.

namespace daidalos::renderer {

namespace {

constexpr glm::vec3 kLuma{0.2126f, 0.7152f, 0.0722f};
/// The encoded mid-grey contrast turns about: 0.18 in linear light.
constexpr float kPivot = 0.46f;
constexpr float kEncode = 1.0f / 2.2f;
/// The hue, from 0 to 1, of the warmest light: a flame's orange, about 25 degrees.
constexpr float kWarmHue = 0.07f;

float Smoothstep(float edge0, float edge1, float x) {
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - (2.0f * t));
}

/// From 0 to 1: how much a colour is warm light: a hue from orange to yellow, coloured enough, and bright, as a
/// flame and the pool beside it are; a wall it lights dimly is not.
float Warmness(glm::vec3 color) {
    const float high = std::max(color.r, std::max(color.g, color.b));
    const float low = std::min(color.r, std::min(color.g, color.b));
    const float chroma = high - low;
    if (high <= 1e-4f || chroma <= 1e-6f) {
        return 0.0f;
    }
    float hue = 0.0f;
    if (high == color.r) {
        hue = (color.g - color.b) / chroma;
    } else if (high == color.g) {
        hue = 2.0f + ((color.b - color.r) / chroma);
    } else {
        hue = 4.0f + ((color.r - color.g) / chroma);
    }
    hue /= 6.0f;
    hue -= std::floor(hue);
    float distance = std::abs(hue - kWarmHue);
    distance = std::min(distance, 1.0f - distance);
    const float luma = (0.2126f * color.r) + (0.7152f * color.g) + (0.0722f * color.b);
    return (1.0f - Smoothstep(0.06f, 0.13f, distance)) * Smoothstep(0.15f, 0.4f, chroma / high) *
           Smoothstep(0.03f, 0.3f, luma);
}

/// Channel multipliers for a white balance, of a luminance of 1.
glm::vec3 WhiteBalance(float temperature, float tint) {
    const glm::vec3 scale = glm::vec3(1.0f - (0.3f * temperature), 1.0f, 1.0f + (0.3f * temperature)) *
                            glm::vec3(1.0f - (0.1f * tint), 1.0f + (0.2f * tint), 1.0f - (0.1f * tint));
    const glm::vec3 positive = glm::max(scale, glm::vec3(0.0f));
    return positive / std::max(glm::dot(positive, kLuma), 1e-4f);
}

} // namespace

ColorGrade Lerp(const ColorGrade& a, const ColorGrade& b, float t) {
    const auto mix = [t](auto x, auto y) { return x + ((y - x) * t); };
    return {.temperature = mix(a.temperature, b.temperature),
            .tint = mix(a.tint, b.tint),
            .lift = mix(a.lift, b.lift),
            .gamma = mix(a.gamma, b.gamma),
            .gain = mix(a.gain, b.gain),
            .contrast = mix(a.contrast, b.contrast),
            .saturation = mix(a.saturation, b.saturation),
            .keepWarm = mix(a.keepWarm, b.keepWarm),
            .shadows = mix(a.shadows, b.shadows),
            .highlights = mix(a.highlights, b.highlights),
            .black = mix(a.black, b.black),
            .grain = mix(a.grain, b.grain),
            .vignette = mix(a.vignette, b.vignette)};
}

bool ChangesColor(const ColorGrade& grade) {
    ColorGrade colour = grade;
    colour.grain = 1.0f;
    colour.vignette = 1.0f;
    return colour != ColorGrade{};
}

glm::vec3 Grade(glm::vec3 color, const ColorGrade& grade) {
    color = glm::clamp(color, 0.0f, 1.0f);
    const float warm = grade.keepWarm * Warmness(color);
    color *= glm::mix(WhiteBalance(grade.temperature, grade.tint), glm::vec3(1.0f), warm);
    glm::vec3 encoded = glm::pow(glm::min(color, 1.0f), glm::vec3(kEncode));
    encoded = (encoded * grade.gain) + (grade.lift * (1.0f - encoded));
    encoded = glm::pow(glm::max(encoded, 0.0f), 1.0f / glm::max(grade.gamma, glm::vec3(0.01f)));
    encoded = kPivot + ((encoded - kPivot) * grade.contrast);
    color = glm::pow(glm::clamp(encoded, 0.0f, 1.0f), glm::vec3(2.2f));
    const float luma = glm::dot(color, kLuma);
    const float saturation = glm::mix(grade.saturation, std::max(grade.saturation, 1.0f), warm);
    color = glm::max(luma + ((color - luma) * saturation), 0.0f);
    const float tone = std::pow(std::clamp(luma, 0.0f, 1.0f), kEncode);
    color *= glm::mix(grade.shadows, glm::vec3(1.0f), Smoothstep(0.0f, 0.5f, tone)) *
             glm::mix(glm::vec3(1.0f), grade.highlights, Smoothstep(0.5f, 1.0f, tone));
    color = grade.black + (color * (1.0f - grade.black));
    return glm::clamp(color, 0.0f, 1.0f);
}

} // namespace daidalos::renderer
