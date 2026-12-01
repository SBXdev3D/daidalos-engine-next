// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

// Light that scatters under skin (ADR-0155), after Jimenez's separable subsurface scattering (2015): the
// denoised diffuse light of skin pixels, per unit of diffuse color, is blurred along one axis, then the other,
// by d'Eon and Luebke's sum of Gaussians for skin (2007), whose red reaches farthest. Distances are measured
// between the pixels' points in the world, so the blur keeps its width in meters at every distance, and a
// tap that leaves the skin, or falls far in front of or behind it, takes the center's light instead: nothing
// bleeds in from behind a head, nor out of it. Pixels that are not skin are copied.

#define DAI_NO_MESH_PUSH_CONSTANTS
#include "MeshTypes.slangh"

struct SkinPushConstants {
    uint frameBuffer;
    uint source;  // The diffuse light, sampled.
    uint depth;   // The G-buffer's depth, sampled.
    uint layers;  // The G-buffer's layers, whose fourth word holds the shading (PackShading).
    uint output;  // Storage index of the image written.
    uint width;
    uint height;
    uint vertical; // 0 blurs across, 1 down.
};

[[vk::push_constant]] SkinPushConstants g_push;
[[vk::binding(0, 0)]] Texture2D<uint4> g_layerTextures[];
[[vk::binding(4, 0)]] [[vk::image_format("rgba16f")]] RWTexture2D<float4> g_storageImages[];

// d'Eon and Luebke's skin: six Gaussians, their variances in square millimeters and their weights in red,
// green and blue, for a profile 4 mm across, which the material's scatter distance scales.
static const uint kGaussians = 6;
static const float kVariances[kGaussians] = { 0.0064, 0.0484, 0.187, 0.567, 1.99, 7.41 };
static const float3 kWeights[kGaussians] = {
    float3(0.233, 0.455, 0.649), float3(0.100, 0.336, 0.344), float3(0.118, 0.198, 0.000),
    float3(0.113, 0.007, 0.007), float3(0.358, 0.004, 0.000), float3(0.078, 0.000, 0.000),
};
static const float kProfileMeters = 0.004;
// Taps on each side of the center, spread over three of the widest Gaussian's deviations.
static const int kTaps = 8;
static const uint kGroupSize = 8;

float3 Profile(float millimeters) {
    float3 sum = float3(0.0, 0.0, 0.0);
    for (uint i = 0; i < kGaussians; ++i) {
        sum += kWeights[i] * exp(-millimeters * millimeters / (2.0 * kVariances[i])) / sqrt(kVariances[i]);
    }
    return sum;
}

float3 PositionOf(FrameData frame, int2 pixel) {
    const float depth = g_textures[g_push.depth].Load(int3(pixel, 0)).r;
    return WorldPosition(frame, (float2(pixel) + 0.5) * frame.screenTexel, depth);
}

[numthreads(kGroupSize, kGroupSize, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    if (id.x >= g_push.width || id.y >= g_push.height) {
        return;
    }
    const int2 pixel = int2(id.xy);
    const float4 center = g_textures[g_push.source].Load(int3(pixel, 0));
    const uint shading = g_layerTextures[g_push.layers].Load(int3(pixel, 0)).w;
    const float depth = g_textures[g_push.depth].Load(int3(pixel, 0)).r;
    if (ShadingKind(shading) != 1 || depth <= 0.0) { // Bsdf's kShadingSkin.
        g_storageImages[g_push.output][pixel] = center;
        return;
    }
    const FrameData frame = g_frames[g_push.frameBuffer][0];
    const float scale = max(ShadingScatter(shading), 1e-5) / kProfileMeters;
    const int2 axis = g_push.vertical != 0 ? int2(0, 1) : int2(1, 0);
    const float3 position = WorldPosition(frame, (float2(pixel) + 0.5) * frame.screenTexel, depth);
    // Pixels per meter here, from the next pixel's point along the axis.
    const int2 next = clamp(pixel + axis, int2(0, 0), int2(g_push.width, g_push.height) - 1);
    const float meterPerPixel = max(distance(PositionOf(frame, next), position), 1e-6);
    // Three deviations of the widest Gaussian, in pixels.
    const float reach = 3.0 * sqrt(kVariances[kGaussians - 1]) * 0.001 * scale / meterPerPixel;
    if (reach < 1.0) {
        g_storageImages[g_push.output][pixel] = center;
        return;
    }
    // Each tap weighs the profile at its distance times the span of the axis it stands for, in millimeters of
    // the profile; the center stands for its own pixel.
    const float toProfile = meterPerPixel * 1000.0 / scale;
    float3 weights = Profile(0.0) * toProfile;
    float3 sum = center.rgb * weights;
    for (int side = -1; side <= 1; side += 2) {
        for (int tap = 1; tap <= kTaps; ++tap) {
            const float step = reach * float(tap * tap) / float(kTaps * kTaps); // Denser near the center.
            const int2 at = pixel + axis * int(round(step)) * side;
            if (any(at < 0) || at.x >= int(g_push.width) || at.y >= int(g_push.height)) {
                continue;
            }
            const float3 there = PositionOf(frame, at);
            const float millimeters = distance(there, position) * 1000.0 / scale;
            // The span between this tap and the last, in pixels.
            const float span = max(reach * float(2 * tap - 1) / float(kTaps * kTaps), 1.0);
            const float3 weight = Profile(millimeters) * span * toProfile;
            const bool skin = ShadingKind(g_layerTextures[g_push.layers].Load(int3(at, 0)).w) == 1;
            // Far in front or behind: another surface.
            const bool near = abs(dot(there - position, normalize(frame.cameraPosition - position))) < 4.0 * kProfileMeters * scale;
            const float3 light = skin && near ? g_textures[g_push.source].Load(int3(at, 0)).rgb : center.rgb;
            sum += light * weight;
            weights += weight;
        }
    }
    g_storageImages[g_push.output][pixel] = float4(sum / max(weights, 1e-6), center.a);
}
