// Copyright mzoesch. All rights reserved.

///
/// A pbr material for human skin (Materials/Skin). The skin of a whole body is one color (its tone) that maps of the
/// body change from place to place, and that the parameters of a character layer marks and age onto:
/// - Melanin makes skin browner, blood redder. Maps say how much more or less of each a place has (lighter palms,
///   redder lips and cheeks, darker knuckles, ...), and where veins show through.
/// - Marks (freckles, moles, age spots, blemishes) are spread over the body. A character has as many of each as its
///   parameters say, and which ones its pattern says.
/// - Old skin has wrinkles and crepey skin, is uneven, drier, a little sallow, and shows its veins more.
///
/// Opaque and single sided. Everything that is not listed is the default pbr material (@see Pbr.slang).
///
/// The parameters of the material mean:
/// - base_color:          The albedo of the most of the skin, before the maps and the marks change it.
/// - subsurface_color:    The color of the light that scatters below the surface, changed as the base color is.
/// - specular_roughness:  Of the most of the skin. The arm map makes some places rougher or smoother.
/// - coat_*:              The film of oil (sebum) on top, which follows the relief. Its weight is scaled by how oily
///                        a place is (the arm map) and how young the skin is.
/// - shader_parameters:   Of a character, each in [0,1]:
///                        0: Age (0 is about 18 years, 1 about 90). 1: Freckles. 2: Moles. 3: Age spots.
///                        4: Blemishes. 5: Veins. 6: Unevenness of the tone. 7: Pattern (which marks).
///                        8: Flush (how much the blood of the maps shows).
///
/// The textures are maps of a body in its texture coordinates, all optional (without, the skin is plain):
/// - normal:    The relief of every skin in tangent space: Creases, nails, a grain. Scaled by normal_scale.
/// - arm:       r: Occlusion of the creases. g: Roughness relative to the most of the skin (0.8). a: How oily.
/// - shader_0:  Pigments. r: Melanin, g: blood (both signed: 0.5 is none). b: Veins. a: Blotches (signed).
/// - shader_1:  Freckles (r: shape, g: rank) and moles (b: shape, a: rank).
/// - shader_2:  Age spots (r: shape, g: rank) and blemishes (b: shape, a: rank).
/// - shader_3:  Aging. rg: The relief of old skin in tangent space (xy, 0.5 is flat). b: How deep its wrinkles
///              are. a: How much sun the place gets.
/// A mark is a shape (1 at its middle, falling to 0 beyond its edge, a distance field) and a rank that is the same
/// across it: (band + u) / RANK_BANDS. The band says how early it appears, u (in (0,1)) is random. A mark shows if its
/// rank is below the amount of its kind, after the pattern shifted its u within its band.
/// The maps of the humanoid of Jgc are baked by Plugins/Jgc/Content/Materials/HumanSkin/Generate.py.
///

#include "Jafg.slang"
#include "Jafg/StaticMeshVertex.slang"
#include "Jafg/Pbr.slang"

/// @see the ranks of the marks above.
static const float RANK_BANDS = 4.0;
/// How much of the rank range an amount of one reaches: Some marks of each kind never show, so that patterns differ
/// even with the most marks.
static const float MARK_CAPACITY = 0.88;
/// The albedo of skin without melanin, towards which places with less of it (the palms) go.
static const float3 MELANIN_FREE = float3(0.85, 0.66, 0.56);
/// How much one unit of melanin and of blood absorb per channel (Beer-Lambert). Melanin absorbs the blue the most,
/// blood the green and the blue.
static const float3 MELANIN_ABSORPTION = float3(0.5, 0.8, 1.15);
static const float3 BLOOD_ABSORPTION = float3(0.02, 0.45, 0.38);
/// The tint of veins below fair skin: Their blood scatters back less red.
static const float3 VEIN_TINT = float3(0.68, 0.80, 0.96);
/// The albedo of the pus in the middle of some blemishes.
static const float3 PUS_COLOR = float3(0.85, 0.74, 0.52);
/// The albedo of a mole (eumelanin), darker or lighter per mole.
static const float3 MOLE_COLOR = float3(0.11, 0.06, 0.04);
/// How far a mole and the bump of a blemish rise above the skin (m).
static const float MOLE_HEIGHT = 0.0003;
static const float BLEMISH_HEIGHT = 0.0004;
/// Pores: How many per texel of the maps of the marks (each way, about half a millimeter apart on the face), and how
/// deep they are (m).
static const float PORES_PER_TEXEL = 1.0;
static const float PORE_DEPTH = 0.00003;

struct FRInput
{
    float4 pos: SV_POSITION;
    float3 translation: TRANSLATION;
    float3 normal: NORMAL;
    float2 uv: TEXCOORD0;
    float4 tangent: TANGENT;
    float curvature: CURVATURE;
};

[[shader("vertex")]]
FRInput vertMain(Jafg::StaticMeshVertex input)
{
    float4 world_pos = mul(request.model, float4(input.pos, 1.0));

    FRInput result;

    result.pos = mul(world_data.proj, mul(world_data.view, world_pos));
    result.translation = world_pos.xyz;
    float3x3 model = (float3x3)request.model;
    result.normal = normalize(mul(model, input.normal));
    result.uv = input.uv;
    result.tangent = float4(mul(model, input.tangent.xyz), determinant(model) < 0.0 ? -input.tangent.w : input.tangent.w);
    result.curvature = Jafg::static_mesh_world_curvature(model, input.normal, input.curvature);

    return result;
}

//////////////////////////////////////////////////////////////////////////
// Maps.
//////////////////////////////////////////////////////////////////////////

float _luminance(float3 color)
{
    return dot(color, float3(0.2126, 0.7152, 0.0722));
}

/// The texture at uv, or the fallback without one. The index is uniform for the whole draw call.
float4 _map(uint index, SamplerState sampler, float2 uv, float4 fallback)
{
    if (index == INVALID_INDEX)
    {
        return fallback;
    }
    return bindless_textures[NonUniformResourceIndex(index)].Sample(sampler, uv);
}

/// The rank of a mark after the pattern shifted it within its band.
float4 _shift_ranks(float4 ranks, float pattern)
{
    float4 r = ranks * RANK_BANDS;
    float4 band = floor(r);
    return (band + frac(r - band + pattern)) / RANK_BANDS;
}

/// Whether marks of these ranks show at an amount (in [0,1]), softly, so that they fade in while the amount changes.
float4 _visible(float4 ranks, float amount, float pattern)
{
    return saturate((amount * MARK_CAPACITY - _shift_ranks(ranks, pattern)) / 0.02);
}

/// A random value in [0,1) of a mark, from its rank: How dark or how large it is, compared with others of its kind.
float4 _variation(float4 ranks)
{
    return frac(ranks * 37.71 + 0.31);
}

/// The marks of one kind at a point.
struct Marks
{
    /// How much of the shapes of the shown marks there is (the shapes as filtered, in [0,1]).
    float shape;
    /// The gradient of shape across the texels (d/du, d/dv per texel).
    float2 gradient;
    /// The variation of the mark (@see _variation), if there is one.
    float variation;
};

///
/// The marks of one kind (whose shapes and ranks are two channels of a map) that show with the amount and the
/// pattern. Up close, each texel of the map decides on its own mark before they are filtered: Filtering the shapes and
/// the ranks first would blend a shown mark with a hidden one at their borders. That only works at the base level of
/// the map, though, so further away (where texels get smaller than pixels) the mipmaps take over with an estimate.
/// lod: The level of detail of the map at the point.
///
Marks _marks(uint index, SamplerState sampler, float2 uv, float lod, uint shape_channel, float amount, float pattern)
{
    Marks result;
    result.shape = 0.0;
    result.gradient = float2(0.0, 0.0);
    result.variation = 0.5;
    if (index == INVALID_INDEX)
    {
        return result;
    }
    Texture2D map = bindless_textures[NonUniformResourceIndex(index)];

    uint width;
    uint height;
    map.GetDimensions(width, height);
    float2 size = float2(width, height);
    float2 st = uv * size - 0.5;
    float2 f = frac(st);
    // At the middle of the four texels around uv, so that the gather picks the same ones as f says.
    float2 quad = (floor(st) + 1.0) / size;

    // Gathered as (x: left bottom, y: right bottom, z: right top, w: left top), so that bottom is +v.
    float4 shapes;
    float4 ranks;
    if (shape_channel == 0u)
    {
        shapes = map.GatherRed(sampler, quad);
        ranks = map.GatherGreen(sampler, quad);
    }
    else
    {
        shapes = map.GatherBlue(sampler, quad);
        ranks = map.GatherAlpha(sampler, quad);
    }
    float4 shown = shapes * _visible(ranks, amount, pattern);
    float4 weights = float4((1.0 - f.x) * f.y, f.x * f.y, f.x * (1.0 - f.y), (1.0 - f.x) * (1.0 - f.y));
    float near_shape = dot(shown, weights);
    float near_variation = dot(shown * weights, _variation(ranks)) / max(near_shape, 1e-5);
    // The bilinear patch: d/du and d/dv per texel.
    float2 gradient = float2(
        (shown.z - shown.w) * (1.0 - f.y) + (shown.y - shown.x) * f.y,
        (shown.x - shown.w) * (1.0 - f.x) + (shown.y - shown.z) * f.x);

    // Further away: The share of the marks of a region that show, from its average rank (its band).
    float4 filtered = map.SampleLevel(sampler, uv, max(lod, 0.0));
    float far_shape = shape_channel == 0u ? filtered.r : filtered.b;
    float far_rank = shape_channel == 0u ? filtered.g : filtered.a;
    float band = floor(far_rank * RANK_BANDS) / RANK_BANDS;
    far_shape *= saturate((amount * MARK_CAPACITY - band) * RANK_BANDS);

    float far = saturate(lod - 0.5);
    result.shape = lerp(near_shape, far_shape, far);
    result.gradient = gradient * (1.0 - far);
    result.variation = lerp(saturate(near_variation), 0.5, far);
    return result;
}

/// The slope of smoothstep(e0, e1, x) at x.
float _smoothstep_slope(float e0, float e1, float x)
{
    float t = saturate((x - e0) / (e1 - e0));
    return 6.0 * t * (1.0 - t) / (e1 - e0);
}

/// Pseudo-random value in [0,1) per lattice point. [Hoskins 2014, "Hash without Sine"]
float _hash(float2 p)
{
    float3 p3 = frac(float3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}

///
/// Pores and the fine grain of skin: Pits where smooth value noise (features about one unit of p) is low. The
/// height in [-1,0], and its gradient per unit of p.
///
float _pores(float2 p, out float2 gradient)
{
    float2 i = floor(p);
    float2 f = p - i;
    float2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float2 du = 30.0 * f * f * (f * (f - 2.0) + 1.0);
    float a = _hash(i);
    float b = _hash(i + float2(1.0, 0.0));
    float c = _hash(i + float2(0.0, 1.0));
    float d = _hash(i + float2(1.0, 1.0));
    float value = a + (b - a) * u.x + (c - a) * u.y + (a - b - c + d) * u.x * u.y;
    float2 slope = du * float2(b - a + (a - b - c + d) * u.y, c - a + (a - b - c + d) * u.x);
    // Only the lowest parts are pits, with soft rims.
    float t = saturate((0.45 - value) / 0.45);
    gradient = 2.0 * t * slope / 0.45;
    return -t * t;
}

/// Skin with this much melanin more (or less, if negative). Less goes towards skin without any.
float3 _with_melanin(float3 albedo, float melanin)
{
    if (melanin < 0.0)
    {
        float3 free = max(MELANIN_FREE, albedo);
        return albedo * pow(free / max(albedo, 1e-4), -melanin);
    }
    return albedo * exp(-MELANIN_ABSORPTION * melanin);
}

///
/// The gradient of a height (m) on the surface from its gradient across the texture coordinates, for bump mapping
/// without tangents. [Mikkelsen 2010, "Bump Mapping Unparametrized Surfaces on the GPU"]
///
float3 _surface_gradient(float3 world_pos, float3 n, float2 uv, float2 dh_duv)
{
    float3 dp_dx = ddx(world_pos);
    float3 dp_dy = ddy(world_pos);
    float2 duv_dx = ddx(uv);
    float2 duv_dy = ddy(uv);
    float3 r1 = cross(dp_dy, n);
    float3 r2 = cross(n, dp_dx);
    float det = dot(dp_dx, r1);
    float3 grad_u = (r1 * duv_dx.x + r2 * duv_dy.x);
    float3 grad_v = (r1 * duv_dx.y + r2 * duv_dy.y);
    return abs(det) > 1e-20 ? (dh_duv.x * grad_u + dh_duv.y * grad_v) / det : float3(0.0, 0.0, 0.0);
}

//////////////////////////////////////////////////////////////////////////
// Skin.
//////////////////////////////////////////////////////////////////////////

[[shader("fragment")]]
float4 fragMain(FRInput input, bool front_facing: SV_IsFrontFace): SV_TARGET
{
    Jafg::PbrMaterial material = materials[request.material];
    SamplerState sampler = samplers[NonUniformResourceIndex(material.sampler)];
    float2 uv = Jafg::pbr_material_uv(material, input.uv);

    float age = saturate(material.shader_parameters_0.x);
    float freckles = saturate(material.shader_parameters_0.y);
    float moles = saturate(material.shader_parameters_0.z);
    float age_spots = saturate(material.shader_parameters_0.w);
    float blemishes = saturate(material.shader_parameters_1.x);
    float veins = saturate(material.shader_parameters_1.y);
    float unevenness = saturate(material.shader_parameters_1.z);
    float pattern = frac(material.shader_parameters_1.w * 0.999);
    float flush = saturate(material.shader_parameters_2.x);

    float4 pigment = _map(material.shader_texture_0, sampler, uv, float4(0.5, 0.5, 0.0, 0.5));
    float4 aging = _map(material.shader_texture_3, sampler, uv, float4(0.5, 0.5, 0.0, 0.0));
    float4 arm = _map(material.arm_texture, sampler, uv, float4(1.0, 0.8, 0.0, 0.5));
    float4 relief = _map(material.normal_texture, sampler, uv, float4(0.5, 0.5, 1.0, 1.0));

    // The level of detail of the maps of the marks (they are as large as each other).
    float lod = 0.0;
    if (material.shader_texture_1 != INVALID_INDEX)
    {
        uint width;
        uint height;
        bindless_textures[NonUniformResourceIndex(material.shader_texture_1)].GetDimensions(width, height);
        float2 texels = uv * float2(width, height);
        lod = log2(max(max(length(ddx(texels)), length(ddy(texels))), 1e-6));
    }
    Marks freckle = _marks(material.shader_texture_1, sampler, uv, lod, 0u, freckles, pattern);
    Marks mole = _marks(material.shader_texture_1, sampler, uv, lod, 1u, moles, pattern);
    Marks age_spot = _marks(material.shader_texture_2, sampler, uv, lod, 0u, age_spots, pattern);
    Marks blemish = _marks(material.shader_texture_2, sampler, uv, lod, 1u, blemishes, pattern);

    float exposure = aging.a;
    float blotches = pigment.a * 2.0 - 1.0;
    // Wrinkles start to show in the late twenties.
    float wrinkles = smoothstep(0.08, 1.0, age);

    float freckle_cover = smoothstep(0.05, 0.4, freckle.shape);
    float mole_cover = smoothstep(0.1, 0.3, mole.shape);
    float age_spot_cover = smoothstep(0.0, 0.45, age_spot.shape);
    // A blemish: A red ring around a raised core.
    float blemish_core = smoothstep(0.45, 0.7, blemish.shape);
    float blemish_ring = smoothstep(0.0, 0.55, blemish.shape);

    // Color. How deep the skin is: Melanin hides the blood and the veins below it.

    float3 base = saturate(material.base_color);
    float3 albedo = base;
    float depth = saturate(1.0 - _luminance(base) / _luminance(MELANIN_FREE));

    float melanin = (pigment.r * 2.0 - 1.0)
        + blotches * (0.22 * unevenness + 0.12 * age * exposure)
        + 0.12 * age * exposure
        + freckle_cover * (0.3 + 0.7 * freckle.variation) * 0.9
        + age_spot_cover * (0.3 + 0.3 * age_spot.variation);
    albedo = _with_melanin(albedo, melanin);
    float3 melanin_change = albedo / max(base, 1e-4);

    float blood = (pigment.g * 2.0 - 1.0) * (0.35 + 0.9 * flush)
        + 0.7 * blemish_ring + 0.5 * blemish_core
        + 0.1 * blotches * unevenness
        - 0.15 * age;
    blood *= 1.0 - 0.7 * depth;
    float3 blood_change = exp(-BLOOD_ABSORPTION * blood);

    float vein = pigment.b * veins * (0.45 + 0.55 * age) * (1.0 - 0.85 * depth);
    float3 vein_change = lerp(float3(1.0, 1.0, 1.0), VEIN_TINT, vein);

    // Old skin yellows a little, and its wrinkles are darker inside.
    float3 sallow = lerp(float3(1.0, 1.0, 1.0), float3(1.02, 1.0, 0.9), 0.5 * age);
    float cavity = wrinkles * aging.b;

    albedo *= blood_change * vein_change * sallow * (1.0 - 0.3 * cavity);
    float3 mole_albedo = min(albedo, MOLE_COLOR * (0.6 + 0.8 * mole.variation));
    albedo = lerp(albedo, mole_albedo, mole_cover);
    // Some blemishes have a head of pus.
    float pus = smoothstep(0.85, 0.97, blemish.shape) * step(0.6, blemish.variation);
    albedo = lerp(albedo, PUS_COLOR * _luminance(base) / _luminance(MELANIN_FREE) + 0.3 * PUS_COLOR, 0.7 * pus);

    // The light below the surface passes the blood and the veins more than the surface does.
    float3 subsurface_color = saturate(material.subsurface_color) * melanin_change * blood_change * blood_change
        * vein_change * vein_change * sallow;
    subsurface_color = lerp(subsurface_color, mole_albedo, mole_cover);

    // Surface.

    Jafg::PbrSurface surface = Jafg::evaluate_pbr_surface(material, sampler, uv);
#if JAFG_WITH_EDITOR
    if (Jafg::_should_show(Jafg::WORLD_FLAG_SHOW_ALBEDO))
#endif /* JAFG_WITH_EDITOR */
    {
        surface.base_color = saturate(albedo) * saturate(material.base_weight);
        surface.subsurface_color = saturate(subsurface_color);
    }
    surface.occlusion *= 1.0 - 0.6 * cavity;
    // Drier with age. Inflamed skin is taut and shinier, a mole a little rougher.
    float roughness = material.specular_roughness * (arm.g / 0.8) + 0.12 * age - 0.1 * blemish_core + 0.05 * mole_cover;
#if JAFG_WITH_EDITOR
    if (Jafg::_should_show(Jafg::WORLD_FLAG_SHOW_ROUGHNESS))
#endif /* JAFG_WITH_EDITOR */
    {
        surface.specular_roughness = saturate(roughness);
    }

    // The film of oil: Oilier places carry more of it, old skin less.
    material.coat_weight = saturate(material.coat_weight * (0.3 + 1.4 * arm.a) * (1.0 - 0.6 * age));

    // Relief: Every skin's and old skin's (both normal maps, added as slopes), and the bumps of moles and blemishes.

    float3 geometric_normal = normalize(input.normal);
    float4 tangent = input.tangent;
    if (!front_facing && Jafg::pbr_material_is_double_sided(material))
    {
        geometric_normal = -geometric_normal;
        tangent.w = -tangent.w;
    }
    Jafg::PbrTangentFrame frame = Jafg::_make_tangent_frame(input.translation, geometric_normal, uv, tangent);
    float3 ts_relief = relief.xyz * 2.0 - 1.0;
    if ((material.flags & Jafg::PBR_MATERIAL_FLAG_DIRECTX_NORMALS) != 0u)
    {
        ts_relief.y = -ts_relief.y;
    }
    float2 ts_aging = aging.xy * 2.0 - 1.0;
    float aging_z = sqrt(saturate(1.0 - dot(ts_aging, ts_aging)));
    float normal_scale = material.normal_texture != INVALID_INDEX ? material.normal_scale : 0.0;
    float2 slopes = normal_scale * ts_relief.xy / max(ts_relief.z, 0.1);
    // This shader applies the normal maps itself.
    material.normal_scale = 0.0;
    material.coat_normal_scale = 0.0;
    if (material.shader_texture_3 != INVALID_INDEX)
    {
        slopes += 1.6 * wrinkles * ts_aging / max(aging_z, 0.1);
    }
    float3 n = normalize(frame.t * slopes.x + frame.b * slopes.y + frame.n);

    float2 marks_size = float2(1.0, 1.0);
    if (material.shader_texture_1 != INVALID_INDEX)
    {
        uint width;
        uint height;
        bindless_textures[NonUniformResourceIndex(material.shader_texture_1)].GetDimensions(width, height);
        marks_size = float2(width, height);
    }
    // Moles and the cores of blemishes rise with their shapes: d(height)/d(shape) times the gradients of the shapes.
    float2 dh_duv = (MOLE_HEIGHT * _smoothstep_slope(0.1, 0.6, mole.shape) * mole.gradient
        + BLEMISH_HEIGHT * _smoothstep_slope(0.4, 0.9, blemish.shape) * blemish.gradient) * marks_size;
    // Pores: Larger where the skin is oily and old, faded out before they get smaller than a pixel.
    float2 pore_p = uv * marks_size * PORES_PER_TEXEL;
    float pore_footprint = max(length(ddx(pore_p)), length(ddy(pore_p)));
    float2 pore_gradient;
    _pores(pore_p, pore_gradient);
    float pore_depth = PORE_DEPTH * (0.5 + arm.a + 0.5 * age) * saturate(1.5 - pore_footprint) * (1.0 - mole_cover);
    dh_duv += pore_depth * pore_gradient * marks_size * PORES_PER_TEXEL;
    n = normalize(n - _surface_gradient(input.translation, n, uv, dh_duv));

#if JAFG_WITH_EDITOR
    if (!Jafg::_should_show(Jafg::WORLD_FLAG_SHOW_NORMAL))
    {
        n = geometric_normal;
    }
#endif /* JAFG_WITH_EDITOR */
    surface.base_normal = n;
    // The oil follows the relief, a little smoother.
    surface.coat_normal = normalize(lerp(geometric_normal, n, 0.8));

    Jafg::PbrGeometry geometry;
    geometry.world_pos = input.translation;
    geometry.normal = input.normal;
    geometry.uv = input.uv;
    geometry.tangent = input.tangent;
    geometry.frag_coord = input.pos;
    geometry.front_facing = front_facing;
    geometry.curvature = input.curvature;

    Jafg::PbrResult result = Jafg::evaluate_pbr_lighting(material, geometry, surface, false);
    return float4(result.radiance, 1.0);
}
