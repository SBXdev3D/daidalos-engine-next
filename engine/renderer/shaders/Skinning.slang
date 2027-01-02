// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

// Skins the vertices of one skinned draw into world space, once per frame (ADR-0033). Rasterization and
// ray tracing both use the result, so they see the same surface. Their positions with the previous
// frame's joints go to a second buffer, for motion vectors (ADR-0037).

#define DAI_NO_MESH_PUSH_CONSTANTS
#include "MeshTypes.slangh"

struct SkinningPushConstants {
    uint source;      // The mesh's vertices.
    uint skin;        // Its joints and weights, one per vertex.
    uint joints;      // The frame's joint matrices.
    uint firstJoint;  // Of the draw.
    uint target;      // The skinned vertices.
    uint firstVertex; // Of the draw, in target.
    uint vertexCount;
    uint previousJoints; // Added to a joint's index: the same joint in the previous frame.
    uint previousTarget; // The previous positions, three floats each.
    uint morphs;         // The mesh's morph targets, or kNoMorphs (ADR-0245).
    uint weights;        // How much of each the frame's draws take.
    uint firstMorph;     // Of the draw.
    uint previousMorphs; // Added to a weight's index: the same weight in the previous frame.
};
static const uint kNoMorphs = 0xFFFFFFFF;

[[vk::push_constant]] SkinningPushConstants g_skinning;
[[vk::binding(2, 0)]] RWStructuredBuffer<float> g_skinnedFloats[];
// Each vertex's first delta and the number of deltas, then the deltas, four words each: resources::MorphDelta.
[[vk::binding(2, 0)]] StructuredBuffer<uint> g_morphWords[];

// Adds to a vertex what its mesh's morph targets move it by, for the frame's weights, and its position for the previous
// frame's.
void Morph(uint vertex, inout float3 position, inout float3 normal, inout float3 previous) {
    const StructuredBuffer<uint> words = g_morphWords[g_skinning.morphs];
    const uint last = words[vertex + 1];
    for (uint delta = words[vertex]; delta < last; ++delta) {
        const uint word = g_skinning.vertexCount + 1 + delta * 4;
        const uint first = words[word];
        const uint second = words[word + 1];
        const uint third = words[word + 2];
        const uint weight = g_skinning.firstMorph + (first & 0xFFFF);
        const float now = g_vertexFloats[g_skinning.weights][weight];
        // Not f16tof32, which Slang compiles to 16-bit arithmetic, a feature that the device does not turn on.
        const float3 move = float3(unpackHalf2x16ToFloat(first).y, unpackHalf2x16ToFloat(second));
        position += move * now;
        normal += float3(unpackHalf2x16ToFloat(third), unpackHalf2x16ToFloat(words[word + 3]).x) * now;
        previous += move * g_vertexFloats[g_skinning.weights][weight + g_skinning.previousMorphs];
    }
}

// The joints of a vertex, blended by their weights (ADR-0020), from the frame's joints or, after
// previousJoints, the previous frame's.
float4x4 SkinMatrix(uint vertex, uint first) {
    const SkinVertex skin = g_skins[g_skinning.skin][vertex];
    const uint joints = g_skinning.joints;
    return g_joints[joints][first + (skin.joints01 & 0xFFFF)].matrix * skin.weight0 +
           g_joints[joints][first + (skin.joints01 >> 16)].matrix * skin.weight1 +
           g_joints[joints][first + (skin.joints23 & 0xFFFF)].matrix * skin.weight2 +
           g_joints[joints][first + (skin.joints23 >> 16)].matrix * skin.weight3;
}

[numthreads(64, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    const uint vertex = id.x;
    if (vertex >= g_skinning.vertexCount) {
        return;
    }
    float source[kVertexFloats];
    for (uint index = 0; index < kVertexFloats; ++index) {
        source[index] = g_vertexFloats[g_skinning.source][vertex * kVertexFloats + index];
    }
    float3 shape = float3(source[0], source[1], source[2]);
    float3 facing = float3(source[3], source[4], source[5]);
    float3 before = shape;
    if (g_skinning.morphs != kNoMorphs) {
        Morph(vertex, shape, facing, before);
        // Deltas that cancel the normal leave the mesh's own.
        const float size = length(facing);
        facing = size > 1e-4 ? facing / size : float3(source[3], source[4], source[5]);
    }
    const float4x4 world = SkinMatrix(vertex, g_skinning.firstJoint);
    const float3 position = mul(world, float4(shape, 1.0)).xyz;
    const float3 normal = TransformNormal(world, facing);
    // A tangent lies in the surface, so it follows the matrix itself.
    const float3 tangent = mul((float3x3)world, float3(source[6], source[7], source[8]));

    const float skinned[kVertexFloats] = {position.x, position.y, position.z, normal.x,  normal.y,  normal.z,
                                          tangent.x,  tangent.y,  tangent.z,  source[9], source[10], source[11]};
    const uint first = (g_skinning.firstVertex + vertex) * kVertexFloats;
    for (uint index = 0; index < kVertexFloats; ++index) {
        g_skinnedFloats[g_skinning.target][first + index] = skinned[index];
    }

    const float4x4 previousWorld = SkinMatrix(vertex, g_skinning.firstJoint + g_skinning.previousJoints);
    const float3 previous = mul(previousWorld, float4(before, 1.0)).xyz;
    const uint previousFirst = (g_skinning.firstVertex + vertex) * 3;
    g_skinnedFloats[g_skinning.previousTarget][previousFirst] = previous.x;
    g_skinnedFloats[g_skinning.previousTarget][previousFirst + 1] = previous.y;
    g_skinnedFloats[g_skinning.previousTarget][previousFirst + 2] = previous.z;
}
