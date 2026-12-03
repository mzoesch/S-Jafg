// Copyright mzoesch. All rights reserved.

///
/// Turns the six faces of the reflection probe (rendered into the tiles of one atlas) into an octahedral map. Drawn once
/// per face: Each draw writes where its face sees. @see Jafg::LReflectionProbe
///

#include "Jafg.slang"
#include "Jafg/ReflectionProbe.slang"

[[CxxName("Jafg::PC::ReflectionProbeOctahedral")]]
struct PushConstants
{
    /// The view and the projection that the face was rendered with, without the translation.
    float4x4 face_view_proj;
    /// Where the tile of the face is in the atlas (uv).
    float2 tile_min;
    float2 tile_size;
    float2 target_extent;
    /// Half a texel of a face, so that its neighbors in the atlas are never sampled.
    float face_border;
    float _pad0;
};

[[vk::binding(0, 0),UpdateFrequency(Rarely)]] uniform Texture2D atlas;
[[vk::binding(1, 0),UpdateFrequency(Rarely)]] uniform SamplerState atlas_sampler;

[[vk::push_constant]] PushConstants face;

[[shader("vertex")]]
Jafg::ProbeFRInput vertMain(uint vertex_id: SV_VertexID)
{
    return Jafg::probe_fullscreen_triangle(vertex_id);
}

[[shader("fragment")]]
float4 fragMain(Jafg::ProbeFRInput input): SV_TARGET
{
    float3 direction = Jafg::octahedral_decode(input.pos.xy / face.target_extent);
    float4 clip = mul(face.face_view_proj, float4(direction, 1.0));
    if (clip.w <= 0.0)
    {
        discard;
    }
    float2 ndc = clip.xy / clip.w;
    if (any(abs(ndc) > 1.0001))
    {
        discard;
    }
    float2 uv = clamp(ndc * 0.5 + 0.5, face.face_border, 1.0 - face.face_border);
    return float4(atlas.SampleLevel(atlas_sampler, face.tile_min + uv * face.tile_size, 0.0).rgb, 1.0);
}
