// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

// Blended surfaces (ADR-0157): glTF's alphaMode BLEND, the house's lace, cobwebs, grime on windows and sheets of
// smoke, drawn after glass over the finished frame, farthest first, each pixel blended by its alpha. They are
// thin: lit as a sheet that sends what reaches either side of it both ways, as the particles' puffs are, by a few
// of the frame's lights, chosen among candidates, each with a shadow ray; and by the indirect light of the
// surface behind the pixel, which is close behind for most of them (a curtain before its window, a cobweb in its
// corner). They have no depth target: like glass, they test the G-buffer's depth themselves, and write none.

#include "MeshCommon.slangh"
#include "RayQueries.slangh"
#include "Lights.slangh"
import Bsdf;

// Lights sampled for each pixel: a sheet has no denoiser, only temporal antialiasing.
static const uint kBlendedLights = 2;
// Alpha below this draws nothing.
static const float kLeastAlpha = 1.0 / 255.0;

// The indirect light behind a pixel, per unit of diffuse color, averaged over a cross: the trace is noisy.
float3 IndirectBehind(FrameData frame, int2 pixel) {
    if (frame.indirectTexture == kNoTexture) {
        return float3(0.0, 0.0, 0.0);
    }
    float3 sum = float3(0.0, 0.0, 0.0);
    const int2 offsets[5] = { int2(0, 0), int2(2, 0), int2(-2, 0), int2(0, 2), int2(0, -2) };
    for (uint i = 0; i < 5; ++i) {
        sum += g_textures[frame.indirectTexture].Load(int3(max(pixel + offsets[i], int2(0, 0)), 0)).rgb;
    }
    return sum / 5.0;
}

float4 PSMain(VertexOutput input, bool isFrontFace : SV_IsFrontFace) : SV_Target {
    const FrameData frame = g_frames[g_push.frameBuffer][0];
    // Behind what the G-buffer drew: hidden. Reverse-Z: nearer is larger.
    const int2 pixel = int2(input.clipPosition.xy);
    if (input.clipPosition.z < g_textures[frame.depthTexture].Load(int3(pixel, 0)).r) {
        discard;
    }
    const MaterialData material = g_materials[g_push.materialBuffer][g_push.materialIndex];
    const float4 baseColor =
        material.baseColorFactor * SampleTexture(material.baseColorTexture, input.uv, float4(1.0, 1.0, 1.0, 1.0));
    if (baseColor.a < kLeastAlpha) {
        discard;
    }
    const float3 toCamera = frame.cameraPosition - input.worldPosition;
    const float3 view = toCamera / max(length(toCamera), 0.0001);
    float3 faceNormal = normalize(cross(ddy(input.worldPosition), ddx(input.worldPosition)));
    if (dot(faceNormal, view) < 0.0) {
        faceNormal = -faceNormal;
    }
    const float4 metallicRoughness =
        SampleTexture(material.metallicRoughnessTexture, input.uv, float4(1.0, 1.0, 1.0, 1.0));
    const float metallic = saturate(material.metallicFactor * metallicRoughness.b);
    const float3 diffuseColor = baseColor.rgb * (1.0 - metallic);

    Receiver receiver;
    receiver.relief = 0;
    receiver.position = input.worldPosition;
    receiver.origin = OffsetOrigin(input.worldPosition, faceNormal);
    receiver.faceNormal = faceNormal;
    receiver.normal = faceNormal;
    receiver.view = view;
    receiver.diffuseColor = diffuseColor;
    receiver.f0 = float3(0.0, 0.0, 0.0);
    receiver.roughness = 1.0;
    receiver.layers = NoLayers();
    receiver.response = kRespondEverywhere; // From either side, as a thin sheet.
    receiver.emissiveSpecular = true;
    receiver.nearest = kNearestLight;
    uint random = Pcg(uint(pixel.y) * 65521u + uint(pixel.x)) ^ Pcg(frame.frameIndex * 26699u + 11u);
    float3 light = float3(0.0, 0.0, 0.0);
    for (uint i = 0; i < kBlendedLights; ++i) {
        // A sheet lit from behind sends its light through: its shadow rays leave from the side the light is on.
        light += SampleDirectLight(frame, receiver, random, g_push.instanceBuffer, g_push.materialBuffer);
    }
    light /= float(kBlendedLights);
    light += diffuseColor * IndirectBehind(frame, pixel);
    float3 emission = material.emissiveFactor *
                      SampleTexture(material.emissiveTexture, input.uv, float4(1.0, 1.0, 1.0, 1.0)).rgb * frame.exposure;
    emission *= g_instances[g_push.instanceBuffer][g_push.instanceIndex].emissiveScale;
    // The fog between the camera and the sheet veils it; what is behind it is fogged already (ADR-0051).
    const float4 fog = FogAt(frame, float2(pixel) * frame.screenTexel + frame.screenTexel * 0.5,
                             dot(input.worldPosition - frame.cameraPosition, frame.cameraForward), uint2(pixel));
    return float4(ThroughFog(fog, light + emission), baseColor.a);
}
