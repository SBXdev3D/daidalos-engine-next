// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <glm/vec3.hpp>

namespace daidalos::renderer {

/// A colour grade (ADR-0197): how the image a display shows is turned, after the tone map, as a colourist
/// turns a film. It works on display colours, linear Rec. 709 from 0 to 1, so the same grade holds in SDR and
/// in HDR10, whose highlights are spread from the graded image. The renderer bakes it into a 3D table each time
/// it changes (shaders/ColorGrade.slang, the GPU twin of Grade below). Every field at its default changes
/// nothing; grades are blended field by field (Lerp).
struct ColorGrade {
    /// White balance, from -1 (warmer, towards orange) to 1 (colder, towards blue), and from -1 (towards
    /// magenta) to 1 (towards green). The brightness stays.
    float temperature = 0.0f;
    float tint = 0.0f;
    /// Lift, gamma and gain per channel, on the gamma-encoded image: lift raises the shadows (or crushes them,
    /// below 0) and leaves white; gamma bends the mid-tones, above 1 brighter; gain scales all of it.
    glm::vec3 lift{0.0f};
    glm::vec3 gamma{1.0f};
    glm::vec3 gain{1.0f};
    /// Contrast about the mid-grey of the encoded image, 1 for none.
    float contrast = 1.0f;
    /// 0 is grey, 1 the colours as they are, above 1 richer.
    float saturation = 1.0f;
    /// From 0 to 1: how much warm light, a flame's orange, a lamp's yellow, bright, is spared the saturation's
    /// cut and the white balance. 1 keeps the flames and their pools warm in a cold grade, while the walls they
    /// light dimly go cold.
    float keepWarm = 0.0f;
    /// Multiplies the shadows and the highlights per channel: split toning, a green-black in the shadows.
    glm::vec3 shadows{1.0f};
    glm::vec3 highlights{1.0f};
    /// The level of black in linear light, from 0: a faded print's blacks are not black. Small: 0.002 already
    /// shows as 1/30 of white on a display.
    float black = 0.0f;
    /// Multiply the user's film grain and vignette (ADR-0063), which a level tunes to its look.
    float grain = 1.0f;
    float vignette = 1.0f;

    [[nodiscard]] bool operator==(const ColorGrade&) const = default;
};

/// Each field from a towards b, by t from 0 to 1.
[[nodiscard]] ColorGrade Lerp(const ColorGrade& a, const ColorGrade& b, float t);

/// Whether the table would change no colour; grain and vignette aside.
[[nodiscard]] bool ChangesColor(const ColorGrade& grade);

/// A display colour, linear Rec. 709 from 0 to 1, graded: the CPU twin of the baked table.
[[nodiscard]] glm::vec3 Grade(glm::vec3 color, const ColorGrade& grade);

} // namespace daidalos::renderer
