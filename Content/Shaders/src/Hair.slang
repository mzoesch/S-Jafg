// Copyright mzoesch. All rights reserved.

///
/// A pbr material for hair made of cards (Materials/Hair, @see Jgc::BuildHumanoidHair): Strips with the picture of many
/// strands, that are cut out along them. Drawn from both sides.
///
/// The texture coordinates point into an atlas of cards: u runs across the strands, v along them, from the root (0) to
/// the tip (1). The tangents of the mesh follow them, so they run across the strands.
///
/// The hair has two colors, the main one and the random one, each with a color ramp from the root to the tip, a
/// metalness, a roughness and a glow of its own. Every strand has one of them, by its random value: The random factor is
/// the share of the strands that have the random color, from none (0) over half of them (0.5) to all (1). Few strands
/// are right between both and blend them.
///
/// The parameters of the material mean:
/// - base_color:            Unused, the colors are those of the ramps.
/// - base_metalness, specular_roughness, emission_luminance: Of the main color. The hair glows in its own color (at
///                          full brightness), times emission_color, which is shared.
/// - shader_parameters:     0: The random factor.
///                          1 to 3: The metalness, the roughness and the emission luminance of the random color.
///                          4 to 19: The ramp of the main color, 4 stops as (red, green, blue, position).
///                          20 to 35: The ramp of the random color.
///                          36 and 37: How the ramp of the main and of the random color is interpolated (RAMP_*).
///                          38 and 39: How many stops the ramp of the main and of the random color has.
///                          The colors are linear. The positions are along the intercept and ascend.
/// - specular_roughness_anisotropy, ...: As of the default material. The anisotropy is along the tangent, so it makes
///                          the highlight a band across the strands.
///
/// The textures are:
/// - shader_0:  r: Ambient occlusion between the strands of a card. g: A random value per strand. b: The intercept,
///              where along its strand a texel is, from the root (0) to the tip (1). a: The opacity, which needs the
///              flags AlphaMask and AlphaFromShader0, so that every other pass cuts out the same.
/// - normal:    The relief of the strands in tangent space.
/// They are made by Plugins/Jgc/Content/Rigged/Human/PackHairTextures.py.
///
/// The edges of the strands are smooth: A pixel at an edge covers only some of its samples (see _sample_mask). Passes
/// without multisampling (the shadows, the depth) cut hard at the alpha cutoff.
///
/// Editor builds can draw the channels of shader_0 instead of the shaded hair (WORLD_FLAG_DEBUG_HAIR_*).
///

#include "Jafg.slang"
#include "Jafg/StaticMeshVertex.slang"
#include "Jafg/Pbr.slang"

/// How much the occlusion between strands also darkens what the lights reflect, not only the ambient light: The shadow
/// maps are too coarse for single strands.
static const float STRAND_SHADOWING = 0.6;

/// How wide a strand is across the atlas (in u), about 6 texels of 8192.
static const float STRAND_WIDTH = 0.00073;
/// The average random value of the strands.
static const float MEAN_RANDOM = 0.48;
/// How far a random value is from the random factor for a strand that has only one of the colors.
static const float RANDOM_BLEND = 0.05;

struct FROutput
{
    float4 color: SV_TARGET;
    /// The samples that the hair covers.
    uint coverage: SV_Coverage;
};

struct FRInput
{
    float4 pos: SV_POSITION;
    float3 translation: TRANSLATION;
    float3 normal: NORMAL;
    float2 uv: TEXCOORD0;
    float4 tangent: TANGENT;
};

[[shader("vertex")]]
FRInput vertMain(Jafg::StaticMeshVertex input)
{
    float4 world_pos = mul(request.model, float4(input.pos, 1.0));
    float3x3 model = (float3x3)request.model;

    FRInput result;
    result.pos = mul(world_data.proj, mul(world_data.view, world_pos));
    result.translation = world_pos.xyz;
    result.normal = normalize(mul(model, input.normal));
    result.uv = input.uv;
    result.tangent = float4(mul(model, input.tangent.xyz), determinant(model) < 0.0 ? -input.tangent.w : input.tangent.w);
    return result;
}

#if JAFG_WITH_EDITOR
///
/// The channels of the hair texture that the editor asks for: One in gray, several in their own color channel. False
/// if it asks for none. The target encodes sRGB, so the values are decoded to show up as they are in the texture.
///
bool _debug_channels(float4 packed, out float3 color)
{
    bool occlusion = (world_data.Flags & Jafg::WORLD_FLAG_DEBUG_HAIR_OCCLUSION) != 0u;
    bool random = (world_data.Flags & Jafg::WORLD_FLAG_DEBUG_HAIR_RANDOM) != 0u;
    bool intercept = (world_data.Flags & Jafg::WORLD_FLAG_DEBUG_HAIR_INTERCEPT) != 0u;

    uint count = uint(occlusion) + uint(random) + uint(intercept);
    color = float3(occlusion ? packed.r : 0.0, random ? packed.g : 0.0, intercept ? packed.b : 0.0);
    if (count == 1u)
    {
        float value = color.r + color.g + color.b;
        color = float3(value, value, value);
    }
    color = maths::srgb_to_linear(color, 2.4);
    return count > 0u;
}
#endif /* JAFG_WITH_EDITOR */

/// Stable across the shader barrier. @see Jgc::EHumanoidHairRampMode
static const uint RAMP_LINEAR   = 0u;
static const uint RAMP_EASE     = 1u;
static const uint RAMP_CONSTANT = 2u;
static const uint RAMP_CARDINAL = 3u;
static const uint RAMP_B_SPLINE = 4u;

///
/// The color of a ramp with count stops (red, green, blue, position) at a position, as the color ramps of Blender
/// (BKE_colorband_evaluate). Jgc::GetHumanoidHairRampDisplayColor does the same for the customization panel.
///
float3 _ramp(float4 stops[4], uint mode, uint count, float position)
{
    // The stops around the position. Before the first and after the last one, both are the same.
    uint next = 0u;
    for (uint i = 0u; i < count; ++i)
    {
        next += stops[i].a <= position ? 1u : 0u;
    }
    float4 left = stops[max(next, 1u) - 1u];
    float4 right = stops[min(next, count - 1u)];
    if (mode == RAMP_CONSTANT)
    {
        return saturate(left.rgb);
    }

    float left_position = next == 0u ? 0.0 : left.a;
    float right_position = next == count ? 1.0 : right.a;
    // One at the left stop, zero at the right one.
    float t = right_position > left_position ? saturate((right_position - position) / (right_position - left_position))
        : next == count ? 1.0 : 0.0;
    if (mode == RAMP_CARDINAL || mode == RAMP_B_SPLINE)
    {
        float3 before = stops[max(next, 2u) - 2u].rgb;
        float3 after = stops[min(next + 1u, count - 1u)].rgb;
        float t2 = t * t;
        float t3 = t2 * t;
        float4 w;
        if (mode == RAMP_CARDINAL)
        {
            const float c = 0.71;
            w = float4(-c * t3 + 2.0 * c * t2 - c * t, (2.0 - c) * t3 + (c - 3.0) * t2 + 1.0
                , (c - 2.0) * t3 + (3.0 - 2.0 * c) * t2 + c * t, c * t3 - c * t2);
        }
        else
        {
            w = float4(-t3 + 3.0 * t2 - 3.0 * t + 1.0, 3.0 * t3 - 6.0 * t2 + 4.0
                , -3.0 * t3 + 3.0 * t2 + 3.0 * t + 1.0, t3) / 6.0;
        }
        return saturate(w.x * after + w.y * right.rgb + w.z * left.rgb + w.w * before);
    }
    if (mode == RAMP_EASE)
    {
        t = t * t * (3.0 - 2.0 * t);
    }
    return saturate(lerp(right.rgb, left.rgb, t));
}

///
/// How much of the random color there is at a point, for the random value there and the random factor.
///
/// Up close, strands whose value is below the factor have the random color. Further away, a pixel (or a texel of a
/// smaller mip) covers several strands, and their values average out: They get close to MEAN_RANDOM, and would nearly
/// all be on the same side of the factor. So they are spread again by how many strands there are, and the share of the
/// strands takes over the more of them there are. Has to be called in uniform control flow.
///
float _random_share(float random, float factor, float strands)
{
    random = saturate(0.5 + (random - MEAN_RANDOM) * clamp(sqrt(strands), 1.0, 4.0));
    // At least a pixel wide, so that the borders between strands are not jagged.
    float blend = clamp(0.5 * fwidth(random), RANDOM_BLEND, 0.25);
    float threshold = lerp(-blend, 1.0 + blend, factor);
    float share = saturate((threshold - random) / (2.0 * blend) + 0.5);
    return lerp(share, factor, saturate((strands - 3.0) / 10.0));
}

///
/// How much of a pixel the hair covers: The edge, made a pixel wide. [Golus 2017, "Anti-aliased Alpha Test: The Esoteric
/// Alpha To Coverage"] It fades outwards from the cutoff instead of across it. Otherwise, the hair would get holes where
/// it is barely above the cutoff, through which the head shows as specks. Has to be called in uniform control flow.
///
float _edge_coverage(float alpha, float cutoff)
{
    return saturate((alpha - cutoff) / max(fwidth(alpha), 1e-4) + 1.0);
}

///
/// The samples of a pixel that a coverage in [0,1] fills. The thresholds of the samples are those of the van der Corput
/// sequence, whose first 2, 4, 8, ... values are evenly spread, so it works for every sample count. The noise shifts
/// them, so that the rest that does not fill a whole sample is not lost everywhere at once.
///
uint _sample_mask(float coverage, float noise)
{
    if (coverage >= 1.0)
    {
        return 0xFFFFFFFFu;
    }
    uint mask = 0u;
    for (uint i = 0u; i < 32u; ++i)
    {
        float threshold = frac(float(reversebits(i)) * 2.3283064365386963e-10 + noise);
        mask |= threshold < coverage ? 1u << i : 0u;
    }
    return mask;
}

/// The hue of a color at full brightness, to glow in. Black has none, and glows faintly.
float3 _glow_color(float3 color)
{
    return color / max(max(color.r, max(color.g, color.b)), 0.05);
}

[[shader("fragment")]]
FROutput fragMain(FRInput input, bool front_facing: SV_IsFrontFace)
{
    Jafg::PbrMaterial material = materials[request.material];
    SamplerState sampler = samplers[NonUniformResourceIndex(material.sampler)];
    float2 uv = Jafg::pbr_material_uv(material, input.uv);

    float4 packed = float4(1.0, 0.0, saturate(input.uv.y), 1.0);
    // How many strands a pixel covers, at least as many as a texel does.
    float footprint = length(float2(ddx(uv.x), ddy(uv.x)));
    if (material.shader_texture_0 != INVALID_INDEX)
    {
        uint width;
        uint height;
        bindless_textures[NonUniformResourceIndex(material.shader_texture_0)].GetDimensions(width, height);
        footprint = max(footprint, 1.0 / float(width));
        packed = bindless_textures[NonUniformResourceIndex(material.shader_texture_0)].Sample(sampler, uv);
    }

    Jafg::PbrSurface surface = Jafg::evaluate_pbr_surface(material, sampler, uv);
    uint mask = 0xFFFFFFFFu;
    if ((material.flags & Jafg::PBR_MATERIAL_FLAG_ALPHA_MASK) != 0u)
    {
        float alpha = saturate(material.geometry_opacity) * packed.a;
        mask = _sample_mask(_edge_coverage(alpha, material.alpha_cutoff), Jafg::interleaved_gradient_noise(input.pos.xy));
        // Also outside of the cutoff. How much of the pixel is covered is up to the samples.
        surface.coverage = 1.0;
        surface.covered = mask != 0u;
    }

    // Both colors from the root to the tip, and which of them the strand has.
    uint4 ramps = uint4(round(max(material.shader_parameters_9, 0.0)));
    ramps.zw = clamp(ramps.zw, 1u, 4u);
    float4 main_stops[4] = { material.shader_parameters_1, material.shader_parameters_2, material.shader_parameters_3, material.shader_parameters_4 };
    float4 random_stops[4] = { material.shader_parameters_5, material.shader_parameters_6, material.shader_parameters_7, material.shader_parameters_8 };
    float3 main_color = _ramp(main_stops, ramps.x, ramps.z, packed.b);
    float3 random_color = _ramp(random_stops, ramps.y, ramps.w, packed.b);
    float share = _random_share(packed.g, saturate(material.shader_parameters_0.x), max(footprint / STRAND_WIDTH, 1.0));
    float3 color = lerp(main_color, random_color, share);

    float occlusion = packed.r;
#if JAFG_WITH_EDITOR
    occlusion = Jafg::_should_show(Jafg::WORLD_FLAG_SHOW_OCCLUSION) ? occlusion : 1.0;
#endif /* JAFG_WITH_EDITOR */
    float shadowing = lerp(1.0, occlusion, STRAND_SHADOWING);

#if JAFG_WITH_EDITOR
    if (Jafg::_should_show(Jafg::WORLD_FLAG_SHOW_ALBEDO))
#endif /* JAFG_WITH_EDITOR */
    {
        surface.base_color = color * saturate(material.base_weight);
    }
#if JAFG_WITH_EDITOR
    if (Jafg::_should_show(Jafg::WORLD_FLAG_SHOW_METALLIC))
#endif /* JAFG_WITH_EDITOR */
    {
        surface.metalness = saturate(lerp(material.base_metalness, material.shader_parameters_0.y, share));
    }
#if JAFG_WITH_EDITOR
    if (Jafg::_should_show(Jafg::WORLD_FLAG_SHOW_ROUGHNESS))
#endif /* JAFG_WITH_EDITOR */
    {
        surface.specular_roughness = saturate(lerp(material.specular_roughness, material.shader_parameters_0.z, share));
    }
#if JAFG_WITH_EDITOR
    if (Jafg::_should_show(Jafg::WORLD_FLAG_SHOW_EMISSIVE))
#endif /* JAFG_WITH_EDITOR */
    {
        // Each color glows on its own, so that the glow of one does not tint the strands of the other.
        surface.emission = max(material.emission_color, 0.0) * lerp(
              _glow_color(main_color) * max(material.emission_luminance, 0.0)
            , _glow_color(random_color) * max(material.shader_parameters_0.w, 0.0)
            , share);
    }
    surface.base_color *= shadowing;
    surface.specular_weight *= shadowing;
    surface.occlusion *= occlusion;

    Jafg::PbrGeometry geometry;
    geometry.world_pos = input.translation;
    geometry.normal = input.normal;
    geometry.uv = input.uv;
    geometry.tangent = input.tangent;
    geometry.frag_coord = input.pos;
    geometry.front_facing = front_facing;
    geometry.curvature = 0.0;

    Jafg::PbrResult result = Jafg::evaluate_pbr_lighting(material, geometry, surface, false);
#if JAFG_WITH_EDITOR
    float3 debug_color;
    if (_debug_channels(packed, debug_color))
    {
        result.radiance = debug_color;
    }
#endif /* JAFG_WITH_EDITOR */

    /* After everything that needs derivatives. */
    if (!result.covered)
    {
        discard;
    }
    FROutput output;
    output.color = float4(result.radiance, 1.0);
    output.coverage = mask;
    return output;
}
