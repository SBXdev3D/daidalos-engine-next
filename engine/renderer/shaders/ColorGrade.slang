// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

// Bakes a colour grade (ADR-0197) into a 3D table that the output pass looks colours up in. Each thread writes one
// entry: the gamma-encoded display colour at its place in the grid, decoded, graded. With an input table, the
// grade applies to what that table gives for the same place instead, so that a second grade follows the first.
// ColorGrade.cpp holds the same functions for the CPU.

struct ColorGradePushConstants {
    float4 lift;       // xyz lift, w temperature.
    float4 gamma;      // xyz gamma, w tint.
    float4 gain;       // xyz gain, w contrast.
    float4 shadows;    // xyz shadows, w saturation.
    float4 highlights; // xyz highlights, w keepWarm.
    float black;
    uint input;        // The table graded before, sampled, or kNone for the identity.
    uint output;       // Storage index of the table written.
    uint size;         // Entries along each axis.
};

static const uint kNone = 0xFFFFFFFF;
static const float3 kLuma = float3(0.2126, 0.7152, 0.0722);
static const float kPivot = 0.46;
static const float kEncode = 1.0 / 2.2;
static const float kWarmHue = 0.07;

[[vk::push_constant]] ColorGradePushConstants g_push;
[[vk::binding(0, 0)]] Texture3D g_tables[];
[[vk::binding(4, 0)]] [[vk::image_format("rgba16f")]] RWTexture3D<float4> g_storageTables[];

float Warmness(float3 color) {
    const float high = max(color.r, max(color.g, color.b));
    const float low = min(color.r, min(color.g, color.b));
    const float chroma = high - low;
    if (high <= 1e-4 || chroma <= 1e-6) {
        return 0.0;
    }
    float hue;
    if (high == color.r) {
        hue = (color.g - color.b) / chroma;
    } else if (high == color.g) {
        hue = 2.0 + (color.b - color.r) / chroma;
    } else {
        hue = 4.0 + (color.r - color.g) / chroma;
    }
    hue /= 6.0;
    hue -= floor(hue);
    float distance = abs(hue - kWarmHue);
    distance = min(distance, 1.0 - distance);
    // Bright, as a flame and the pool beside it are; a wall it lights dimly is not.
    return (1.0 - smoothstep(0.06, 0.13, distance)) * smoothstep(0.15, 0.4, chroma / high) *
           smoothstep(0.03, 0.3, dot(color, kLuma));
}

float3 WhiteBalance(float temperature, float tint) {
    const float3 scale = float3(1.0 - 0.3 * temperature, 1.0, 1.0 + 0.3 * temperature) *
                         float3(1.0 - 0.1 * tint, 1.0 + 0.2 * tint, 1.0 - 0.1 * tint);
    const float3 positive = max(scale, 0.0);
    return positive / max(dot(positive, kLuma), 1e-4);
}

float3 Grade(float3 color) {
    color = clamp(color, 0.0, 1.0);
    const float warm = g_push.highlights.w * Warmness(color);
    color *= lerp(WhiteBalance(g_push.lift.w, g_push.gamma.w), float3(1.0, 1.0, 1.0), warm);
    float3 encoded = pow(min(color, 1.0), kEncode);
    encoded = encoded * g_push.gain.xyz + g_push.lift.xyz * (1.0 - encoded);
    encoded = pow(max(encoded, 0.0), 1.0 / max(g_push.gamma.xyz, 0.01));
    encoded = kPivot + (encoded - kPivot) * g_push.gain.w;
    color = pow(clamp(encoded, 0.0, 1.0), 2.2);
    const float luma = dot(color, kLuma);
    const float saturation = lerp(g_push.shadows.w, max(g_push.shadows.w, 1.0), warm);
    color = max(luma + (color - luma) * saturation, 0.0);
    const float tone = pow(clamp(luma, 0.0, 1.0), kEncode);
    color *= lerp(g_push.shadows.xyz, float3(1.0, 1.0, 1.0), smoothstep(0.0, 0.5, tone)) *
             lerp(float3(1.0, 1.0, 1.0), g_push.highlights.xyz, smoothstep(0.5, 1.0, tone));
    color = g_push.black + color * (1.0 - g_push.black);
    return clamp(color, 0.0, 1.0);
}

[numthreads(4, 4, 4)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    if (any(id >= g_push.size)) {
        return;
    }
    float3 color;
    if (g_push.input != kNone) {
        color = g_tables[g_push.input].Load(int4(id, 0)).rgb;
    } else {
        color = pow(float3(id) / float(g_push.size - 1), 2.2);
    }
    g_storageTables[g_push.output][id] = float4(Grade(color), 1.0);
}
