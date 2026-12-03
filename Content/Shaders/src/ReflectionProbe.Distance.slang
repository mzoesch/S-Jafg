// Copyright mzoesch. All rights reserved.

///
/// Turns the depth of the six faces of the reflection probe (rendered into the tiles of one atlas) into an octahedral
/// map of how far the probe sees in each direction (m, 65000 for nothing at all). Reflections follow their rays that far
/// (parallax correction). Drawn once per face, like ReflectionProbe.Octahedral. @see Jafg::LReflectionProbe
///

#include "Jafg.slang"
#include "Jafg/ReflectionProbe.slang"

[[CxxName("Jafg::PC::ReflectionProbeOctahedral")]]
struct PushConstants
{
    float4x4 face_view_proj;
    float2 tile_min;
    float2 tile_size;
    float2 target_extent;
    float face_border;
    float _pad0;
};

/// The linear view space depth of the faces (along their front axes), as the depth prepass writes it.
[[vk::binding(0, 0),UpdateFrequency(Rarely)]] uniform Texture2D<float> depth_atlas;
[[vk::binding(1, 0),UpdateFrequency(Rarely)]] uniform SamplerState depth_sampler;

[[vk::push_constant]] PushConstants face;

/// Beyond this, the probe sees nothing (the depth is cleared far beyond, see LRenderTarget::BackgroundSceneDepth).
static const float MAX_DISTANCE = 65000.0;

[[shader("vertex")]]
Jafg::ProbeFRInput vertMain(uint vertex_id: SV_VertexID)
{
    return Jafg::probe_fullscreen_triangle(vertex_id);
}

[[shader("fragment")]]
float1 fragMain(Jafg::ProbeFRInput input): SV_TARGET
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
    // The view depth of a point one meter along the direction is clip.w, so the distance is the depth over it.
    float depth = depth_atlas.SampleLevel(depth_sampler, face.tile_min + uv * face.tile_size, 0.0);
    return min(depth / clip.w, MAX_DISTANCE);
}
