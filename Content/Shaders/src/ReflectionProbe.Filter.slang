// Copyright mzoesch. All rights reserved.

///
/// Filters the octahedral map of the reflection probe for rough surfaces, into one mip of a map per roughness, and for
/// the diffuse light. @see Jafg::LReflectionProbe
///
/// - roughness >= 0: The light that a surface of this perceptual roughness reflects along the direction of a texel.
///   The GGX lobe around it, as seen straight on (n = v = r). [Karis 2013, "Real Shading in Unreal Engine 4"]
/// - roughness < 0: The light that a surface facing the direction of a texel diffuses (the cosine weighted average of
///   the light around it, so that a white surface is as bright as this).
///

#include "Jafg.slang"
#include "Jafg/ReflectionProbe.slang"

[[CxxName("Jafg::PC::ReflectionProbeFilter")]]
struct PushConstants
{
    float2 target_extent;
    float roughness;
    uint sample_count;
};

[[vk::binding(0, 0),UpdateFrequency(Rarely)]] uniform Texture2D source;
[[vk::binding(1, 0),UpdateFrequency(Rarely)]] uniform SamplerState source_sampler;

[[vk::push_constant]] PushConstants filter;

[[shader("vertex")]]
Jafg::ProbeFRInput vertMain(uint vertex_id: SV_VertexID)
{
    return Jafg::probe_fullscreen_triangle(vertex_id);
}

float3 _source(float3 direction, float lod)
{
    return source.SampleLevel(source_sampler, Jafg::octahedral_encode(direction), lod).rgb;
}

[[shader("fragment")]]
float4 fragMain(Jafg::ProbeFRInput input): SV_TARGET
{
    float3 n = Jafg::octahedral_decode(input.pos.xy / filter.target_extent);
    uint width;
    uint height;
    uint levels;
    source.GetDimensions(0u, width, height, levels);
    float extent = float(width);

    float3 t;
    float3 b;
    Jafg::probe_basis(n, t, b);

    // Diffuse: Cosine weighted, pdf = cos / pi.
    if (filter.roughness < 0.0)
    {
        float3 sum = float3(0.0, 0.0, 0.0);
        for (uint i = 0u; i < filter.sample_count; ++i)
        {
            float2 xi = Jafg::probe_hammersley(i, filter.sample_count);
            float r = sqrt(xi.x);
            float phi = 2.0 * PI * xi.y;
            float cos_theta = sqrt(1.0 - xi.x);
            float3 l = t * (r * cos(phi)) + b * (r * sin(phi)) + n * cos_theta;
            sum += _source(l, Jafg::probe_source_lod(cos_theta / PI, filter.sample_count, extent));
        }
        return float4(sum / float(filter.sample_count), 1.0);
    }

    // A mirror is the map as it is.
    float alpha = filter.roughness * filter.roughness;
    if (alpha < 1e-4)
    {
        return float4(_source(n, 0.0), 1.0);
    }

    float3 sum = float3(0.0, 0.0, 0.0);
    float weight = 0.0;
    float a2 = alpha * alpha;
    for (uint i = 0u; i < filter.sample_count; ++i)
    {
        float2 xi = Jafg::probe_hammersley(i, filter.sample_count);
        float cos_h = sqrt((1.0 - xi.x) / (1.0 + (a2 - 1.0) * xi.x));
        float sin_h = sqrt(1.0 - cos_h * cos_h);
        float phi = 2.0 * PI * xi.y;
        float3 h = t * (sin_h * cos(phi)) + b * (sin_h * sin(phi)) + n * cos_h;
        float3 l = 2.0 * dot(n, h) * h - n;
        float n_dot_l = dot(n, l);
        if (n_dot_l <= 0.0)
        {
            continue;
        }
        // pdf of l = D(h) * cos_h / (4 * dot(v, h)) with v = n, so D / 4.
        float d = a2 / (PI * pow(cos_h * cos_h * (a2 - 1.0) + 1.0, 2.0));
        sum += _source(l, Jafg::probe_source_lod(d * 0.25, filter.sample_count, extent)) * n_dot_l;
        weight += n_dot_l;
    }
    return float4(sum / max(weight, 1e-6), 1.0);
}
